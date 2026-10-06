#pragma once
// ============================================================
// BehaviorTreeRunner : BTAsset を1回分(1 Tick)実行する。ゲーム世界には依存しない。
//   ・Action に到達したら、アクション名をハンドラへ渡す(実際の動きはゲーム側が決める)
//   ・WeightedSelector / IfIntent は、リンクの weight に比例した確率で子を選ぶ
//   ・Simulate で何千回も回して、実際の選択比率を確かめられる(エディタの Dry Run が使う)
//
//   今は全ノードがその場で完結する(Running は未使用)。時間のかかる行動は今後ここを拡張する。
// ============================================================
#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>
#include "BehaviorTreeData.h"

namespace EGGEngine::AI {

    enum class Status { Success, Failure, Running };

    // AI の記憶。今は「狙い」だけ
    struct Blackboard {
        std::string intent;
    };

    class BehaviorTreeRunner {
    public:
        using ActionHandler = std::function<Status(const std::string& actionName)>;
        using AssetLoader = std::function<const BTAsset* (const std::string& treeName)>;   // SubTree 用

        struct Context {
            Blackboard* blackboard = nullptr;
            std::mt19937* rng = nullptr;
            ActionHandler onAction;                  // 未設定なら Action は常に Success
            AssetLoader loadAsset;                   // 未設定なら SubTree は Failure
            std::vector<uint32_t>* trace = nullptr;  // 通ったノード id を記録(トップレベルのツリーのみ。エディタの強調表示用)
        };

        struct SimulationResult {
            std::map<std::string, int> actionCounts;
            int runs = 0;
            int success = 0;
            int failure = 0;
        };

        static Status Run(const BTAsset& asset, Context& ctx) {
            const uint32_t root = asset.RootId();
            if (root == 0 || !ctx.blackboard || !ctx.rng) return Status::Failure;
            return Exec(asset, root, ctx, 0, true);
        }

        // initialIntent から始めて runs 回実行し、Action ごとの回数を数える
        static SimulationResult Simulate(const BTAsset& asset, const std::string& initialIntent, int runs,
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

    private:
        static constexpr int kMaxDepth = 32;   // SubTree の再帰暴走を止める

        static Status Exec(const BTAsset& a, uint32_t id, Context& ctx, int depth, bool top) {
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

        // 候補から重みで1つ選んで実行。失敗したら、残りの候補から重みで選び直す
        static Status ExecWeighted(const BTAsset& a, std::vector<const BTLink*> pool, Context& ctx, int depth, bool top) {
            while (!pool.empty()) {
                const size_t i = PickIndex(pool, *ctx.rng);
                const Status s = Exec(a, pool[i]->to, ctx, depth + 1, top);
                if (s == Status::Success) return Status::Success;
                pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(i));
            }
            return Status::Failure;
        }

        // 重みに比例した確率で index を選ぶ。重み 0 以下は選ばれない(全部 0 のときだけ均等)
        static size_t PickIndex(const std::vector<const BTLink*>& pool, std::mt19937& rng) {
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
    };

} // namespace EGGEngine::AI