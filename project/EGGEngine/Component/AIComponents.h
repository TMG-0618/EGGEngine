#pragma once
// ============================================================
// AI 関連コンポーネント
//   BehaviorTreeAgent : ビヘイビアツリー(resources/ai/<tree>.bt.json)を一定間隔で実行する
//
//   ツリーの Action ノードに到達すると、「eventPrefix + アクション名」のイベントを Raise する。
//     例: Action "Slash" → イベント "AI.Slash"
//   これを受け取る側(TriggerEvent の respawnOnEvent / 自作コンポーネントの OnEvent /
//   SceneObjectManager::SetEventHandler)が、実際の動きを担当する。
//   → ツリー(判断)と、動き(実行)が分離されるので、判断だけをエディタで調整できる。
// ============================================================
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <string>

#include "Component.h"
#include "EGGEngine/AI/BehaviorTreeRunner.h"

namespace EGGEngine {

    class BehaviorTreeAgent : public Component {
    public:
        void Start() override {
            loaded_.clear();
            asset_ = LoadTree(treeName_);
            blackboard_.intent = initialIntent_;
            rng_.seed(std::random_device{}() ^ owner.GetId());
            timer_ = 0.0f;                    // 最初のフレームで1回判断する
            if (!asset_ && !treeName_.empty()) {
                std::printf("[BehaviorTreeAgent] tree not found: %s\n", treeName_.c_str());
            }
        }

        void Update(float dt) override {
            if (!asset_) return;

            timer_ -= dt;
            if (timer_ > 0.0f) return;
            timer_ = tickInterval_;

            AI::BehaviorTreeRunner::Context ctx;
            ctx.blackboard = &blackboard_;
            ctx.rng = &rng_;
            ctx.onAction = [this](const std::string& action) {
                Raise(eventPrefix_ + action);
                return AI::Status::Success;
                };
            ctx.loadAsset = [this](const std::string& name) { return LoadTree(name); };
            AI::BehaviorTreeRunner::Run(*asset_, ctx);
        }

        void Reflect(PropertyVisitor& v) override {
            v.Choice("tree", treeName_, AI::ListAssetNames());
            v.Float("tickInterval", tickInterval_, 0.05f);
            v.Choice("initialIntent", initialIntent_, AI::IntentRegistry::Get().Intents());
            v.String("eventPrefix", eventPrefix_);
        }

        // 現在の狙い(ゲーム側から読む / 書き換える)
        const std::string& GetIntent() const { return blackboard_.intent; }
        void SetIntent(const std::string& intent) { blackboard_.intent = intent; }

    private:
        // ツリーを読み込む(同じ名前は使い回す。見つからなければ nullptr)
        const AI::BTAsset* LoadTree(const std::string& name) {
            if (name.empty()) return nullptr;
            auto it = loaded_.find(name);
            if (it != loaded_.end()) return it->second.get();

            auto tree = std::make_unique<AI::BTAsset>();
            if (!tree->LoadFromFile(AI::AssetPath(name))) {
                loaded_[name] = nullptr;
                return nullptr;
            }
            const AI::BTAsset* raw = tree.get();
            loaded_[name] = std::move(tree);
            return raw;
        }

        std::string treeName_;
        float tickInterval_ = 1.0f;             // 判断する間隔(秒)
        std::string initialIntent_;
        std::string eventPrefix_ = "AI.";

        // 実行時の状態
        const AI::BTAsset* asset_ = nullptr;
        std::map<std::string, std::unique_ptr<AI::BTAsset>> loaded_;
        AI::Blackboard blackboard_;
        std::mt19937 rng_;
        float timer_ = 0.0f;
    };

} // namespace EGGEngine