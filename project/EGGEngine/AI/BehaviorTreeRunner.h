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

        static Status Run(const BTAsset& asset, Context& ctx);

        // initialIntent から始めて runs 回実行し、Action ごとの回数を数える
        static SimulationResult Simulate(const BTAsset& asset, const std::string& initialIntent, int runs,
            const AssetLoader& loader, uint32_t seed);

    private:
        static constexpr int kMaxDepth = 32;   // SubTree の再帰暴走を止める

        static Status Exec(const BTAsset& a, uint32_t id, Context& ctx, int depth, bool top);

        // 候補から重みで1つ選んで実行。失敗したら、残りの候補から重みで選び直す
        static Status ExecWeighted(const BTAsset& a, std::vector<const BTLink*> pool, Context& ctx, int depth, bool top);

        // 重みに比例した確率で index を選ぶ。重み 0 以下は選ばれない(全部 0 のときだけ均等)
        static size_t PickIndex(const std::vector<const BTLink*>& pool, std::mt19937& rng);
    };

} // namespace EGGEngine::AI