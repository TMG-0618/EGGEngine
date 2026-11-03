#include "EGGEngine/AI/BehaviorTreeRunner.h"
#include "EGGEngine/AI/DifficultyManager.h"

#include <algorithm>
#include <cmath>

namespace EGGEngine::AI {

    namespace {

        using Kind = BTValue::Kind;

        BTVec Sub(const BTVec& a, const BTVec& b) { return BTVec{ a.x - b.x, a.y - b.y, a.z - b.z }; }
        float Len(const BTVec& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
        BTVec Normalized(const BTVec& v) {
            const float l = Len(v);
            return l > 1e-6f ? BTVec{ v.x / l, v.y / l, v.z / l } : BTVec{};
        }

        // 数どうしなら数、どちらかがベクトルなら成分ごと
        template <class F>
        BTValue Each2(const BTValue& a, const BTValue& b, F f) {
            if (a.kind == Kind::Vector || b.kind == Kind::Vector) {
                const BTVec x = a.AsVector(), y = b.AsVector();
                return BTValue::Vector(f(x.x, y.x), f(x.y, y.y), f(x.z, y.z));
            }
            return BTValue::Number(f(a.AsNumber(), b.AsNumber()));
        }
        template <class F>
        BTValue Each1(const BTValue& a, F f) {
            if (a.kind == Kind::Vector) return BTValue::Vector(f(a.vector.x), f(a.vector.y), f(a.vector.z));
            return BTValue::Number(f(a.AsNumber()));
        }

        float SafeDiv(float a, float b) { return b != 0.0f ? a / b : 0.0f; }

        float Remap(float v, float inMin, float inMax, float outMin, float outMax) {
            if (inMax == inMin) return outMin;
            float t = (v - inMin) / (inMax - inMin);
            t = (std::max)(0.0f, (std::min)(1.0f, t));
            return outMin + (outMax - outMin) * t;
        }

        bool CompareNumbers(const std::string& op, float a, float b) {
            if (op == "<") return a < b;
            if (op == "<=") return a <= b;
            if (op == ">") return a > b;
            if (op == ">=") return a >= b;
            return false;
        }

    } // namespace

    // ============================================================
    // 実行
    // ============================================================
    Status BehaviorTreeRunner::Run(const BTAsset& asset, Context& ctx) {
        const uint32_t root = asset.RootId();
        if (root == 0 || !ctx.blackboard || !ctx.rng) return Status::Failure;
        ctx.top = &asset;
        ctx.cache.clear();
        ctx.evaluating.clear();
        return Exec(asset, root, ctx, 0, true);
    }

    BehaviorTreeRunner::SimulationResult BehaviorTreeRunner::Simulate(const BTAsset& asset, const std::string& initialIntent, int runs,
        const AssetLoader& loader, uint32_t seed, const std::string* difficulty, const std::map<std::string, BTValue>* variables) {
        SimulationResult result;
        std::mt19937 rng(seed);
        for (int i = 0; i < runs; ++i) {
            Blackboard bb;
            bb.intent = initialIntent;
            if (variables) bb.variables = *variables;
            Context ctx;
            ctx.blackboard = &bb;
            ctx.rng = &rng;
            ctx.loadAsset = loader;
            ctx.difficulty = difficulty;
            ctx.onAction = [&result](const std::string& action) {
                ++result.actionCounts[action];
                return Status::Success;
                };
            const Status s = Run(asset, ctx);
            ++result.runs;
            if (s == Status::Success) ++result.success; else ++result.failure;
        }
        return result;
    }

    Status BehaviorTreeRunner::Exec(const BTAsset& a, uint32_t id, Context& ctx, int depth, bool top) {
        const BTNode* n = a.FindNode(id);
        if (!n || depth > kMaxDepth || IsValueNode(n->type)) return Status::Failure;
        if (top && ctx.trace) ctx.trace->push_back(id);

        switch (n->type) {
        case NodeType::Root: {
            const auto kids = a.ChildLinks(id);
            if (kids.empty()) return Status::Failure;
            return Exec(a, kids[0]->to, ctx, depth + 1, top);
        }
        case NodeType::Sequence: {
            for (const BTLink* l : a.ChildLinks(id)) {
                const Status s = Exec(a, l->to, ctx, depth + 1, top);
                if (s != Status::Success) return s;
            }
            return Status::Success;
        }
        case NodeType::WeightedSelector:
            return ExecWeighted(a, *n, a.ChildLinks(id), ctx, depth, top);
        case NodeType::IfIntent: {
            // 現在の狙いに一致する分岐だけが候補。1つも無ければ「条件が空(それ以外)」の分岐が候補
            const auto kids = a.ChildLinks(id);
            std::vector<const BTLink*> matched, others;
            for (const BTLink* l : kids) {
                if (l->intent.empty()) others.push_back(l);
                else if (l->intent == ctx.blackboard->intent) matched.push_back(l);
            }
            return ExecWeighted(a, *n, matched.empty() ? others : matched, ctx, depth, top);
        }
        case NodeType::IfDifficulty: {
            // 今の難易度に一致する分岐だけが候補。1つも無ければ「条件が空(それ以外)」の分岐が候補
            const std::string& current = ctx.difficulty ? *ctx.difficulty : DifficultyManager::Get().GetCurrent();
            std::vector<const BTLink*> matched, others;
            for (const BTLink* l : a.ChildLinks(id)) {
                if (l->difficulty.empty()) others.push_back(l);
                else if (l->difficulty == current) matched.push_back(l);
            }
            return ExecWeighted(a, *n, matched.empty() ? others : matched, ctx, depth, top);
        }
        case NodeType::IfValue: {
            // 値が条件に合う分岐だけが候補。1つも無ければ「条件が空(else)」の分岐が候補
            const BTValue value = Input(a, *n, "value", ctx);
            std::vector<const BTLink*> matched, others;
            for (const BTLink* l : a.ChildLinks(id)) {
                if (l->cmp.empty()) others.push_back(l);
                else if (MatchBranch(value, *l)) matched.push_back(l);
            }
            return ExecWeighted(a, *n, matched.empty() ? others : matched, ctx, depth, top);
        }
        case NodeType::Condition:
            return Input(a, *n, "condition", ctx).AsBool() ? Status::Success : Status::Failure;
        case NodeType::SetIntent:
            ctx.blackboard->intent = n->intent;
            return Status::Success;
        case NodeType::SetVariable: {
            if (n->key.empty()) return Status::Failure;
            const BTValue value = Input(a, *n, "value", ctx);
            if (n->key == "intent") ctx.blackboard->intent = value.ToString();   // 狙いもここから変えられる
            else ctx.blackboard->variables[n->key] = value;
            if (ctx.onNote) ctx.onNote("Set " + n->key + " = " + value.ToString());
            return Status::Success;
        }
        case NodeType::SetField: {
            const BTValue value = Input(a, *n, "value", ctx);
            const std::string label = n->component + "." + n->field + " = " + value.ToString();
            if (!ctx.world) {
                if (ctx.onNote) ctx.onNote("Set " + label);
                return Status::Success;
            }
            const uint32_t object = ObjectOf(Input(a, *n, "object", ctx), ctx);
            if (object == 0 || !ctx.world->Write(object, n->component, n->index, n->field, value)) {
                Error(a, *n, ctx, "書けません : " + label);
                return Status::Failure;
            }
            return Status::Success;
        }
        case NodeType::Action: {
            std::string action = n->name;
            if (IsInputSet(a, *n, "param")) action += ":" + Input(a, *n, "param", ctx).ToString();
            return ctx.onAction ? ctx.onAction(action) : Status::Success;
        }
        case NodeType::SubTree: {
            if (!ctx.loadAsset) return Status::Failure;
            const BTAsset* sub = ctx.loadAsset(n->subTree);
            if (!sub) return Status::Failure;
            const uint32_t root = sub->RootId();
            if (root == 0) return Status::Failure;
            return Exec(*sub, root, ctx, depth + 1, false);
        }
        default:
            break;
        }
        return Status::Failure;
    }

    float BehaviorTreeRunner::WeightOf(const BTAsset& a, const BTNode& parent, const BTLink& link, Context& ctx) {
        const std::string port = "w:" + std::to_string(link.id);
        if (const BTDataLink* d = a.DataLinkTo(parent.id, port)) return Evaluate(a, d->from, ctx).AsNumber();
        return link.weight;
    }

    Status BehaviorTreeRunner::ExecWeighted(const BTAsset& a, const BTNode& parent, std::vector<const BTLink*> pool, Context& ctx, int depth, bool top) {
        std::vector<float> weights;
        weights.reserve(pool.size());
        for (const BTLink* l : pool) weights.push_back(WeightOf(a, parent, *l, ctx));
        while (!pool.empty()) {
            const size_t i = PickIndex(weights, *ctx.rng);
            const Status s = Exec(a, pool[i]->to, ctx, depth + 1, top);
            if (s == Status::Success) return Status::Success;
            pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(i));
            weights.erase(weights.begin() + static_cast<std::ptrdiff_t>(i));
        }
        return Status::Failure;
    }

    size_t BehaviorTreeRunner::PickIndex(const std::vector<float>& weights, std::mt19937& rng) {
        double total = 0.0;
        for (float w : weights) total += (std::max)(0.0f, w);
        if (total <= 0.0) {
            std::uniform_int_distribution<size_t> d(0, weights.size() - 1);
            return d(rng);
        }
        std::uniform_real_distribution<double> d(0.0, total);
        double r = d(rng);
        size_t lastPositive = 0;
        for (size_t i = 0; i < weights.size(); ++i) {
            const double w = (std::max)(0.0f, weights[i]);
            if (w <= 0.0) continue;
            lastPositive = i;
            r -= w;
            if (r < 0.0) return i;
        }
        return lastPositive;
    }

    bool BehaviorTreeRunner::MatchBranch(const BTValue& value, const BTLink& link) {
        const std::string& op = link.cmp;
        if (op.empty()) return false;
        if (op == "true") return value.AsBool();
        if (op == "false") return !value.AsBool();
        const BTValue a = BTValue::Parse(link.cmpA);
        if (op == "==") return value == a;
        if (op == "!=") return value != a;
        if (op == "between") {
            const float v = value.AsNumber();
            float lo = a.AsNumber(), hi = BTValue::Parse(link.cmpB).AsNumber();
            if (lo > hi) std::swap(lo, hi);
            return v >= lo && v <= hi;
        }
        return CompareNumbers(op, value.AsNumber(), a.AsNumber());
    }

    // ============================================================
    // 値
    // ============================================================
    bool BehaviorTreeRunner::IsInputSet(const BTAsset& a, const BTNode& n, const std::string& port) {
        if (a.DataLinkTo(n.id, port)) return true;
        auto it = n.literals.find(port);
        return it != n.literals.end() && !it->second.IsNone();
    }

    BTValue BehaviorTreeRunner::Input(const BTAsset& a, const BTNode& n, const std::string& port, Context& ctx) {
        if (const BTDataLink* d = a.DataLinkTo(n.id, port)) return Evaluate(a, d->from, ctx);
        auto it = n.literals.find(port);
        return it != n.literals.end() ? it->second : BTValue();
    }

    void BehaviorTreeRunner::Error(const BTAsset& a, const BTNode& n, Context& ctx, const std::string& text) {
        if (ctx.errors && &a == ctx.top) (*ctx.errors)[n.id] = text;
    }

    uint32_t BehaviorTreeRunner::ObjectOf(const BTValue& v, Context& ctx) {
        if (v.kind == Kind::Object) return v.object;
        if (v.kind == Kind::None && ctx.world) return ctx.world->Self();
        return 0;
    }

    BTValue BehaviorTreeRunner::ObjectToPosition(const BTValue& v, Context& ctx) {
        if (v.kind != Kind::Object) return v;
        BTValue position = BTValue::Vector(0.0f, 0.0f, 0.0f);
        if (ctx.world && v.object != 0) ctx.world->Read(v.object, kTransformComponent, 0, "position", position);
        return position;
    }

    BTValue BehaviorTreeRunner::Evaluate(const BTAsset& a, uint32_t id, Context& ctx) {
        const auto key = std::make_pair(&a, id);
        auto cached = ctx.cache.find(key);
        if (cached != ctx.cache.end()) return cached->second;
        const BTNode* n = a.FindNode(id);
        if (!n || !IsValueNode(n->type)) return BTValue();
        // 輪になっている (読み込んだファイルが壊れているときだけ) / 深すぎる
        if (std::find(ctx.evaluating.begin(), ctx.evaluating.end(), key) != ctx.evaluating.end() || ctx.evaluating.size() > 256) return BTValue();

        ctx.evaluating.push_back(key);
        const BTValue v = Compute(a, *n, ctx);
        ctx.evaluating.pop_back();
        ctx.cache[key] = v;
        if (ctx.values && (&a == ctx.top || !ctx.top)) (*ctx.values)[id] = v;
        return v;
    }

    BTValue BehaviorTreeRunner::Compute(const BTAsset& a, const BTNode& n, Context& ctx) {
        const std::string& op = n.op;
        auto in = [&](const char* port) { return Input(a, n, port, ctx); };
        // Math では、オブジェクトはその位置として計算する
        auto num = [&](const char* port) { return ObjectToPosition(in(port), ctx); };

        switch (n.type) {
        case NodeType::Constant:
            return n.value;

        case NodeType::GetGameObject: {
            if (op == "Input") return in("object");
            if (!ctx.world) return n.test;   // Dry Run : test の値 (位置のベクトルなど) をそのオブジェクトの代わりに使う
            uint32_t id = 0;
            if (op == "Self") id = ctx.world->Self();
            else if (op == "Name") id = ctx.world->FindByName(n.key);
            else if (op == "Tag") id = ctx.world->FindByTag(n.key);
            else if (op == "Child") id = ctx.world->FindChild(ctx.world->Self(), n.key);
            else if (op == "Parent") id = ctx.world->Parent(ctx.world->Self());
            if (id == 0) Error(a, n, ctx, "見つかりません : " + op + " " + n.key);
            return BTValue::Object(id);
        }

        case NodeType::GetField: {
            if (!ctx.world) return n.test;
            const BTValue target = in("object");
            const uint32_t object = ObjectOf(target, ctx);
            BTValue out;
            if (object == 0 || !ctx.world->Read(object, n.component, n.index, n.field, out)) {
                Error(a, n, ctx, "読めません : " + n.component + "." + n.field);
                return n.test;
            }
            return out;
        }

        case NodeType::GetVariable: {
            const Blackboard& bb = *ctx.blackboard;
            if (n.key == "intent") return BTValue::String(bb.intent);
            if (n.key == "time") return BTValue::Number(bb.time);
            if (n.key == "difficulty") return BTValue::String(ctx.difficulty ? *ctx.difficulty : DifficultyManager::Get().GetCurrent());
            auto it = bb.variables.find(n.key);
            return it != bb.variables.end() ? it->second : n.test;   // まだ入れていなければ test (初期値)
        }

        case NodeType::Math: {
            if (op == "Add") {
                const BTValue x = num("a"), y = num("b");
                if (x.kind == Kind::String || y.kind == Kind::String) return BTValue::String(x.ToString() + y.ToString());
                return Each2(x, y, [](float p, float q) { return p + q; });
            }
            if (op == "Subtract") return Each2(num("a"), num("b"), [](float p, float q) { return p - q; });
            if (op == "Multiply") return Each2(num("a"), num("b"), [](float p, float q) { return p * q; });
            if (op == "Divide")   return Each2(num("a"), num("b"), [](float p, float q) { return SafeDiv(p, q); });
            if (op == "Modulo")   return Each2(num("a"), num("b"), [](float p, float q) { return q != 0.0f ? std::fmod(p, q) : 0.0f; });
            if (op == "Power")    return Each2(num("a"), num("b"), [](float p, float q) { return std::pow(p, q); });
            if (op == "Min")      return Each2(num("a"), num("b"), [](float p, float q) { return (std::min)(p, q); });
            if (op == "Max")      return Each2(num("a"), num("b"), [](float p, float q) { return (std::max)(p, q); });
            if (op == "Abs")      return Each1(num("a"), [](float p) { return std::fabs(p); });
            if (op == "Negate")   return Each1(num("a"), [](float p) { return -p; });
            if (op == "Sqrt")     return Each1(num("a"), [](float p) { return p > 0.0f ? std::sqrt(p) : 0.0f; });
            if (op == "Floor")    return Each1(num("a"), [](float p) { return std::floor(p); });
            if (op == "Ceil")     return Each1(num("a"), [](float p) { return std::ceil(p); });
            if (op == "Round")    return Each1(num("a"), [](float p) { return std::round(p); });
            if (op == "Sign")     return Each1(num("a"), [](float p) { return p > 0.0f ? 1.0f : (p < 0.0f ? -1.0f : 0.0f); });
            if (op == "Length") {
                const BTValue x = num("a");
                return BTValue::Number(x.kind == Kind::Vector ? Len(x.vector) : std::fabs(x.AsNumber()));
            }
            if (op == "Distance") {
                const BTValue x = num("a"), y = num("b");
                if (x.kind == Kind::Vector || y.kind == Kind::Vector) return BTValue::Number(Len(Sub(x.AsVector(), y.AsVector())));
                return BTValue::Number(std::fabs(x.AsNumber() - y.AsNumber()));
            }
            if (op == "Direction") return BTValue::Vector(Normalized(Sub(num("to").AsVector(), num("from").AsVector())));
            if (op == "Normalize") {
                const BTValue x = num("a");
                if (x.kind == Kind::Vector) return BTValue::Vector(Normalized(x.vector));
                const float p = x.AsNumber();
                return BTValue::Number(p > 0.0f ? 1.0f : (p < 0.0f ? -1.0f : 0.0f));
            }
            if (op == "Dot") {
                const BTVec x = num("a").AsVector(), y = num("b").AsVector();
                return BTValue::Number(x.x * y.x + x.y * y.y + x.z * y.z);
            }
            if (op == "Cross") {
                const BTVec x = num("a").AsVector(), y = num("b").AsVector();
                return BTValue::Vector(x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x);
            }
            if (op == "Clamp") {
                const BTValue v = num("value");
                const BTValue lo = num("min"), hi = num("max");
                const BTValue low = Each2(v, lo, [](float p, float q) { return (std::max)(p, q); });
                return Each2(low, hi, [](float p, float q) { return (std::min)(p, q); });
            }
            if (op == "Lerp") {
                const float t = num("t").AsNumber();
                return Each2(num("a"), num("b"), [t](float p, float q) { return p + (q - p) * t; });
            }
            if (op == "Remap") {
                return BTValue::Number(Remap(num("value").AsNumber(), num("inMin").AsNumber(), num("inMax").AsNumber(),
                    num("outMin").AsNumber(), num("outMax").AsNumber()));
            }
            if (op == "X") return BTValue::Number(num("a").AsVector().x);
            if (op == "Y") return BTValue::Number(num("a").AsVector().y);
            if (op == "Z") return BTValue::Number(num("a").AsVector().z);
            if (op == "Vector") return BTValue::Vector(num("x").AsNumber(), num("y").AsNumber(), num("z").AsNumber());
            if (op == "Flatten") { BTVec v = num("a").AsVector(); v.y = 0.0f; return BTValue::Vector(v); }
            return BTValue();
        }

        case NodeType::Compare: {
            if (op == "Between") {
                const float v = in("value").AsNumber();
                float lo = in("min").AsNumber(), hi = in("max").AsNumber();
                if (lo > hi) std::swap(lo, hi);
                return BTValue::Bool(v >= lo && v <= hi);
            }
            const BTValue x = in("a"), y = in("b");
            if (op == "==") return BTValue::Bool(x == y);
            if (op == "!=") return BTValue::Bool(x != y);
            if (x.kind == Kind::String && y.kind == Kind::String) {
                if (op == "<") return BTValue::Bool(x.text < y.text);
                if (op == "<=") return BTValue::Bool(x.text <= y.text);
                if (op == ">") return BTValue::Bool(x.text > y.text);
                if (op == ">=") return BTValue::Bool(x.text >= y.text);
            }
            return BTValue::Bool(CompareNumbers(op, x.AsNumber(), y.AsNumber()));
        }

        case NodeType::Logic: {
            if (op == "Not") return BTValue::Bool(!in("a").AsBool());
            const bool x = in("a").AsBool();
            if (op == "And") return BTValue::Bool(x && in("b").AsBool());
            if (op == "Or") return BTValue::Bool(x || in("b").AsBool());
            if (op == "Xor") return BTValue::Bool(x != in("b").AsBool());
            return BTValue();
        }

        case NodeType::Random: {
            std::mt19937& rng = *ctx.rng;
            if (op == "Chance") {
                const float p = (std::max)(0.0f, (std::min)(1.0f, in("p").AsNumber()));
                return BTValue::Bool(std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < p);
            }
            float lo = in("min").AsNumber(), hi = in("max").AsNumber();
            if (lo > hi) std::swap(lo, hi);
            if (op == "Integer") {
                const int a0 = static_cast<int>(std::ceil(lo)), b0 = static_cast<int>(std::floor(hi));
                if (b0 < a0) return BTValue::Number(static_cast<float>(a0));
                return BTValue::Number(static_cast<float>(std::uniform_int_distribution<int>(a0, b0)(rng)));
            }
            if (hi == lo) return BTValue::Number(lo);
            return BTValue::Number(std::uniform_real_distribution<float>(lo, hi)(rng));
        }

        default:
            return BTValue();
        }
    }

} // namespace EGGEngine::AI
