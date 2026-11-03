#pragma once
// ============================================================
// BehaviorTreeRunner : BTAsset を1回分(1 Tick)実行する。ゲーム世界には依存しない (読むときは World 越し)。
//   ・Action に到達したら、アクション名をハンドラへ渡す(実際の動きはゲーム側が決める)
//   ・WeightedSelector / IfIntent / IfDifficulty / IfValue は、リンクの weight に比例した確率で子を選ぶ
//     (重みのピンに値をつないでいれば、その値が重み)
//   ・IfDifficulty は Context::difficulty (空なら DifficultyManager の今の難易度) で分岐する
//   ・値のノードは、使われたときに計算する。1 回の実行の中では 1 度だけ計算して使い回す (Random も同じ値)
//   ・Simulate で何千回も回して、実際の選択比率を確かめられる(エディタの Dry Run が使う)
//
//   今は全ノードがその場で完結する(Running は未使用)。時間のかかる行動は今後ここを拡張する。
// ============================================================
#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>
#include "BehaviorTreeData.h"

namespace EGGEngine::AI {

    enum class Status { Success, Failure, Running };

    // AI の記憶
    struct Blackboard {
        std::string intent;
        std::map<std::string, BTValue> variables;   // SetVariable / スクリプトの AI::SetFloat などで入れる
        float time = 0.0f;                          // 動き始めてからの秒数 (GetVariable "time")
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
            const std::string* difficulty = nullptr; // IfDifficulty で使う難易度。nullptr なら DifficultyManager の今の難易度
            World* world = nullptr;                  // ゲームの世界。nullptr (Dry Run) なら、世界を読むノードは test の値を使う
            std::function<void(const std::string&)> onNote;      // SetVariable / SetField をしたときの記録 (Dry Run の表示用)
            std::map<uint32_t, BTValue>* values = nullptr;       // 計算した値ノードの値 (トップレベルのツリーのみ。エディタの表示用)
            std::map<uint32_t, std::string>* errors = nullptr;   // 読めなかった値など (トップレベルのツリーのみ)

            // ---- 実行中に使う (呼ぶ側は触らない) ----
            const BTAsset* top = nullptr;
            std::map<std::pair<const BTAsset*, uint32_t>, BTValue> cache;
            std::vector<std::pair<const BTAsset*, uint32_t>> evaluating;
        };

        struct SimulationResult {
            std::map<std::string, int> actionCounts;
            int runs = 0;
            int success = 0;
            int failure = 0;
        };

        static Status Run(const BTAsset& asset, Context& ctx);

        // initialIntent から始めて runs 回実行し、Action ごとの回数を数える
        //   difficulty : IfDifficulty で使う難易度 (nullptr なら DifficultyManager の今の難易度)
        //   variables  : AI の変数の初期値 (毎回この状態から始める)
        static SimulationResult Simulate(const BTAsset& asset, const std::string& initialIntent, int runs,
            const AssetLoader& loader, uint32_t seed, const std::string* difficulty = nullptr,
            const std::map<std::string, BTValue>* variables = nullptr);

        // 値ノード id の値を計算する (エディタの表示用にも使う)
        static BTValue Evaluate(const BTAsset& a, uint32_t id, Context& ctx);

        // IfValue の分岐条件に value が合うか
        static bool MatchBranch(const BTValue& value, const BTLink& link);

        // 重みを使うノード parent の子 link の重み (重みのピンにつないでいればその値)
        static float WeightOf(const BTAsset& a, const BTNode& parent, const BTLink& link, Context& ctx);

    private:
        static constexpr int kMaxDepth = 32;   // SubTree の再帰暴走を止める

        static Status Exec(const BTAsset& a, uint32_t id, Context& ctx, int depth, bool top);

        // 候補から重みで1つ選んで実行。失敗したら、残りの候補から重みで選び直す
        static Status ExecWeighted(const BTAsset& a, const BTNode& parent, std::vector<const BTLink*> pool, Context& ctx, int depth, bool top);

        // 重みに比例した確率で index を選ぶ。重み 0 以下は選ばれない(全部 0 のときだけ均等)
        static size_t PickIndex(const std::vector<float>& weights, std::mt19937& rng);

        // ---- 値 ----
        static BTValue Input(const BTAsset& a, const BTNode& n, const std::string& port, Context& ctx);
        static bool IsInputSet(const BTAsset& a, const BTNode& n, const std::string& port);
        static BTValue Compute(const BTAsset& a, const BTNode& n, Context& ctx);
        static uint32_t ObjectOf(const BTValue& v, Context& ctx);   // None は自分
        static BTValue ObjectToPosition(const BTValue& v, Context& ctx);
        static void Error(const BTAsset& a, const BTNode& n, Context& ctx, const std::string& text);
    };

} // namespace EGGEngine::AI
