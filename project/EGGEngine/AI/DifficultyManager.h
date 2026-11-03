#pragma once
// ============================================================
// DifficultyManager : 今のゲームの難易度 (どこからでも取得・変更できる)
//
//   ・難易度の名前の一覧は AI::DifficultyRegistry (resources/ai/difficulties.json)。
//     Behavior Tree ウィンドウの「Difficulties (難易度)」で足す
//   ・ビヘイビアツリーの IfDifficulty ノードが、今の難易度で分岐する
//   ・シーンを切り替えても残る (アプリを閉じるまで)
//
//   コードから :
//     const std::string& d = DifficultyManager::Get().GetCurrent();     // 今の難易度
//     if (DifficultyManager::Get().Is("Hard")) { ... }
//     DifficultyManager::Get().SetCurrent("Hard");                        // 変える
//   シーンから (ボタン・トリガー・イベント) : DifficultySetter コンポーネント (EGGEngine/Component/AIComponents.h)
// ============================================================
#include <cstdint>
#include <string>

#include "EGGEngine/AI/BehaviorTreeData.h"

namespace EGGEngine {

    class DifficultyManager {
    public:
        static DifficultyManager& Get() {
            static DifficultyManager instance;
            return instance;
        }

        // 今の難易度。まだ決めていなければ、一覧の最初の物 (一覧も空なら "")
        const std::string& GetCurrent() {
            if (!chosen_) {
                const auto& list = AI::DifficultyRegistry::Get().Difficulties();
                current_ = list.empty() ? std::string() : list.front();
            }
            return current_;
        }

        bool Is(const std::string& name) { return GetCurrent() == name; }

        // 変える (一覧に無い名前も入れられる。そのときは IfDifficulty では「それ以外」の分岐になる)
        void SetCurrent(const std::string& name) {
            if (chosen_ && current_ == name) return;
            current_ = name;
            chosen_ = true;
            ++revision_;
        }

        // 一覧の中での番号 (簡単な順に並べておけば、数で比べられる)。一覧に無ければ -1
        int GetIndex() {
            const auto& list = AI::DifficultyRegistry::Get().Difficulties();
            const std::string& current = GetCurrent();
            for (size_t i = 0; i < list.size(); ++i) if (list[i] == current) return static_cast<int>(i);
            return -1;
        }

        // 変わるたびに 1 増える (変わったかを毎フレーム調べたいとき)
        uint64_t GetRevision() const { return revision_; }

    private:
        DifficultyManager() = default;
        std::string current_;
        bool chosen_ = false;
        uint64_t revision_ = 0;
    };

} // namespace EGGEngine
