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
//   ツリーの値のノード (GetObject / GetField) は、BehaviorTreeWorld を通してシーンの値を読む。
//   スクリプトからは AI::SetIntent / AI::SetFloat / AI::Tick などで、狙い・変数を変えられる。
//   Play 中は Behavior Tree ウィンドウの「Live」で、通った道と値ノードの値を見られる (LiveAgents)
//
//   DifficultySetter : 今の難易度 (DifficultyManager) を変える
//     difficulty   : 変えた後の難易度 (Behavior Tree ウィンドウの「Difficulties」で足した名前)
//     event        : このイベントが届いたら変える ("名前:値" の形でも動く)。
//                    ボタンなら UIButton の clickEvent と同じ名前を書く (例 : "Option.Hard")
//     onStart      : Play を始めたら (このオブジェクトが出てきたら) すぐ変える
//     onTrigger    : トリガーに何か (triggerTag が空でなければ、そのタグの物) が入ったら変える
//     changedEvent : 変えたときに "<changedEvent>:<難易度>" を出す (空なら出さない。UIText の bindEvent で表示もできる)
// ============================================================
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <string>

#include <algorithm>
#include <vector>

#include "Component.h"
#include "EGGEngine/AI/BehaviorTreeRunner.h"
#include "EGGEngine/AI/BehaviorTreeWorld.h"
#include "EGGEngine/AI/DifficultyManager.h"

namespace EGGEngine {

    class BehaviorTreeAgent : public Component {
    public:
        BehaviorTreeAgent() { LiveAgents().push_back(this); }
        ~BehaviorTreeAgent() override {
            auto& live = LiveAgents();
            live.erase(std::remove(live.begin(), live.end(), this), live.end());
        }
        BehaviorTreeAgent(const BehaviorTreeAgent&) = delete;
        BehaviorTreeAgent& operator=(const BehaviorTreeAgent&) = delete;

        // 今ある BehaviorTreeAgent 全部 (エディタの Live 表示用)
        static std::vector<BehaviorTreeAgent*>& LiveAgents() { static std::vector<BehaviorTreeAgent*> list; return list; }

        void Start() override {
            loaded_.clear();
            asset_ = LoadTree(treeName_);
            blackboard_.intent = initialIntent_;   // 変数はそのまま (先に Start したスクリプトが AI::SetFloat で入れた物を消さない)
            blackboard_.time = 0.0f;
            world_ = std::make_unique<BehaviorTreeWorld>(*this);
            rng_.seed(std::random_device{}() ^ owner.GetId());
            timer_ = 0.0f;                    // 最初のフレームで1回判断する
            started_ = true;
            if (!asset_ && !treeName_.empty()) {
                std::printf("[BehaviorTreeAgent] tree not found: %s\n", treeName_.c_str());
            }
        }

        void Update(float dt) override {
            blackboard_.time += dt;
            if (!asset_) return;

            timer_ -= dt;
            if (timer_ > 0.0f) return;
            timer_ = tickInterval_;
            Tick();
        }

        // 今すぐ 1 回判断する
        void Tick() {
            if (!asset_) return;
            AI::BehaviorTreeRunner::Context ctx;
            ctx.blackboard = &blackboard_;
            ctx.rng = &rng_;
            ctx.world = world_.get();
            lastTrace_.clear();
            lastValues_.clear();
            lastErrors_.clear();
            lastActions_.clear();
            ctx.trace = &lastTrace_;
            ctx.values = &lastValues_;
            ctx.errors = &lastErrors_;
            ctx.onAction = [this](const std::string& action) {
                lastActions_.push_back(action);
                Raise(eventPrefix_ + action);
                return AI::Status::Success;
                };
            ctx.loadAsset = [this](const std::string& name) { return LoadTree(name); };
            AI::BehaviorTreeRunner::Run(*asset_, ctx);
            ++tickCount_;
        }

        // 次のフレームで判断し直す (スクリプトの AI::Tick)
        void RequestTick() { timer_ = 0.0f; }

        void Reflect(PropertyVisitor& v) override {
            v.Choice("tree", treeName_, AI::ListAssetNames());
            v.Float("tickInterval", tickInterval_, 0.05f);
            v.Choice("initialIntent", initialIntent_, AI::IntentRegistry::Get().Intents());
            v.String("eventPrefix", eventPrefix_);
        }

        // 現在の狙い(ゲーム側から読む / 書き換える)
        const std::string& GetIntent() const { return blackboard_.intent; }
        void SetIntent(const std::string& intent) { blackboard_.intent = intent; }

        // AI の変数 (ツリーの GetVariable で読める)
        void SetVariable(const std::string& key, const AI::BTValue& value) {
            if (key == "intent") blackboard_.intent = value.ToString();
            else if (!key.empty()) blackboard_.variables[key] = value;
        }
        bool GetVariable(const std::string& key, AI::BTValue& out) const {
            if (key == "intent") { out = AI::BTValue::String(blackboard_.intent); return true; }
            if (key == "time") { out = AI::BTValue::Number(blackboard_.time); return true; }
            auto it = blackboard_.variables.find(key);
            if (it == blackboard_.variables.end()) return false;
            out = it->second;
            return true;
        }

        // ---- エディタの Live 表示用 (最後に判断したときの記録) ----
        const std::string& TreeName() const { return treeName_; }
        bool IsRunning() const { return started_ && events != nullptr; }
        const AI::Blackboard& GetBlackboard() const { return blackboard_; }
        const std::vector<uint32_t>& LastTrace() const { return lastTrace_; }
        const std::map<uint32_t, AI::BTValue>& LastValues() const { return lastValues_; }
        const std::map<uint32_t, std::string>& LastErrors() const { return lastErrors_; }
        const std::vector<std::string>& LastActions() const { return lastActions_; }
        int TickCount() const { return tickCount_; }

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
        std::unique_ptr<BehaviorTreeWorld> world_;
        std::mt19937 rng_;
        float timer_ = 0.0f;
        bool started_ = false;

        // 最後に判断したときの記録
        std::vector<uint32_t> lastTrace_;
        std::map<uint32_t, AI::BTValue> lastValues_;
        std::map<uint32_t, std::string> lastErrors_;
        std::vector<std::string> lastActions_;
        int tickCount_ = 0;
    };

    class DifficultySetter : public Component {
    public:
        void Start() override {
            if (onStart_) Apply();
        }

        void OnEvent(const std::string& name, GameObject /*sender*/) override {
            if (event_.empty()) return;
            // 自分が出した「変えた」イベントには反応しない (同じ名前を書いたときに止まらなくならないように)
            if (!changedEvent_.empty() && name.compare(0, changedEvent_.size(), changedEvent_) == 0) return;
            if (name == event_ || (name.size() > event_.size() && name.compare(0, event_.size(), event_) == 0 && name[event_.size()] == ':')) Apply();
        }

        void OnTriggerEnter(GameObject other) override {
            if (!onTrigger_) return;
            if (!triggerTag_.empty() && other.GetTag() != triggerTag_) return;
            Apply();
        }

        void Reflect(PropertyVisitor& v) override {
            v.Choice("difficulty", difficulty_, AI::DifficultyRegistry::Get().Difficulties());
            v.String("event", event_);
            v.Bool("onStart", onStart_);
            v.Bool("onTrigger", onTrigger_);
            v.String("triggerTag", triggerTag_);
            v.String("changedEvent", changedEvent_);
        }

        // 今の難易度を difficulty にする (コードからも呼べる)
        void Apply() {
            if (difficulty_.empty()) return;
            DifficultyManager::Get().SetCurrent(difficulty_);
            if (!changedEvent_.empty()) Raise(changedEvent_ + ":" + difficulty_);
        }

    private:
        std::string difficulty_;
        std::string event_;
        bool onStart_ = false;
        bool onTrigger_ = false;
        std::string triggerTag_;
        std::string changedEvent_ = "Difficulty.Changed";
    };

} // namespace EGGEngine