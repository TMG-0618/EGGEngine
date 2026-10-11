#include "EGGEngine/AI/BehaviorTreeRunner.h"

namespace EGGEngine::AI {

    Status BehaviorTreeRunner::Run(const BTAsset& asset, Context& ctx) {
        const uint32_t root = asset.RootId();
        if (root == 0 || !ctx.blackboard || !ctx.rng) return Status::Failure;
        return Exec(asset, root, ctx, 0, true);
    }

    BehaviorTreeRunner::SimulationResult BehaviorTreeRunner::Simulate(const BTAsset& asset, const std::string& initialIntent, int runs,
        const AssetLoader& loader, uint32_t seed) {
        SimulationResult result;
        std::mt19937 rng(seed);
        for (int i = 0; i < runs; ++i) {
            Blackboard bb;
            bb.intent = initialIntent;
            Context ctx;
            ctx.blackboard = &bb;
            ctx.rng = &rng;
            ctx.loadAsset = loader;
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
        if (!n || depth > kMaxDepth) return Status::Failure;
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
            return ExecWeighted(a, a.ChildLinks(id), ctx, depth, top);
        case NodeType::IfIntent: {
            // 現在の狙いに一致する分岐だけが候補。1つも無ければ「条件が空(それ以外)」の分岐が候補
            const auto kids = a.ChildLinks(id);
            std::vector<const BTLink*> matched, others;
            for (const BTLink* l : kids) {
                if (l->intent.empty()) others.push_back(l);
                else if (l->intent == ctx.blackboard->intent) matched.push_back(l);
            }
            return ExecWeighted(a, matched.empty() ? others : matched, ctx, depth, top);
        }
        case NodeType::SetIntent:
            ctx.blackboard->intent = n->intent;
            return Status::Success;
        case NodeType::Action:
            return ctx.onAction ? ctx.onAction(n->name) : Status::Success;
        case NodeType::SubTree: {
            if (!ctx.loadAsset) return Status::Failure;
            const BTAsset* sub = ctx.loadAsset(n->subTree);
            if (!sub) return Status::Failure;
            const uint32_t root = sub->RootId();
            if (root == 0) return Status::Failure;
            return Exec(*sub, root, ctx, depth + 1, false);
        }
        }
        return Status::Failure;
    }

    Status BehaviorTreeRunner::ExecWeighted(const BTAsset& a, std::vector<const BTLink*> pool, Context& ctx, int depth, bool top) {
        while (!pool.empty()) {
            const size_t i = PickIndex(pool, *ctx.rng);
            const Status s = Exec(a, pool[i]->to, ctx, depth + 1, top);
            if (s == Status::Success) return Status::Success;
            pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(i));
        }
        return Status::Failure;
    }

    size_t BehaviorTreeRunner::PickIndex(const std::vector<const BTLink*>& pool, std::mt19937& rng) {
        double total = 0.0;
        for (const BTLink* l : pool) total += (std::max)(0.0f, l->weight);
        if (total <= 0.0) {
            std::uniform_int_distribution<size_t> d(0, pool.size() - 1);
            return d(rng);
        }
        std::uniform_real_distribution<double> d(0.0, total);
        double r = d(rng);
        size_t lastPositive = 0;
        for (size_t i = 0; i < pool.size(); ++i) {
            const double w = (std::max)(0.0f, pool[i]->weight);
            if (w <= 0.0) continue;
            lastPositive = i;
            r -= w;
            if (r < 0.0) return i;
        }
        return lastPositive;
    }

} // namespace EGGEngine::AI
