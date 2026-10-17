#pragma once
// ============================================================
// SceneSwitcher : メニューバーの「Scene」メニュー
//   - 現在のシーン名を常に表示
//   - シーン一覧から選んで切り替え / 現在のシーンを再読み込み
//   - 編集中のシーンに未保存の変更があれば、保存 / 破棄 / キャンセルを確認する
//   - ゲーム中(UI のボタンなど)からの切り替えは、Play 中だったなら切り替え先でも Play を続ける
//     (メニューや Project ウィンドウから手で切り替えた場合は、編集状態で開く)
//
//   ゲーム側のシーン一覧は SceneManager が SetScenes で渡す
//   (エディタがゲーム側の TitleScene.h などを知らなくて済むようにするため)
// ============================================================
#ifdef EGG_EDITOR

#include <functional>
#include <string>
#include <vector>

#include "SceneID.h"
#include "EGGEngine/SceneManager/SceneManager.h"

namespace EGGEngine {

    class SceneSwitcher {
    public:
        struct SceneInfo {
            SceneID id;
            std::string name;
        };

        static SceneSwitcher* GetInstance();

        // シーン一覧と、切り替え要求の呼び出し先(SceneManager::RequestChange)を登録
        // requestChange の第2引数は、データシーン(SceneID::Data)のときのファイルパス(それ以外は空)
        void SetScenes(std::vector<SceneInfo> scenes, std::function<void(SceneID, const std::string&)> requestChange);

        // シーンが切り替わったときに SceneManager から呼ぶ
        void SetCurrent(SceneID id, const std::string& dataScenePath = std::string());
        SceneID GetCurrent() const { return current_; }
        // 今開いているシーンの名前(メニューに出ているもの)
        std::string GetCurrentName() const { return NameOf(current_, currentPath_); }
        // 今 Play 中なら、次にシーンが切り替わった後も Play を続けるよう予約する
        // (エディタを隠している(F12)間のゲーム中の切り替え用。SceneManager が切り替えの直前に呼ぶ)
        void KeepPlayingAfterSwitch();
        // 今開いているデータシーンのファイル(データシーンでなければ空)
        const std::string& GetCurrentDataScenePath() const { return currentPath_; }

        // ゲーム中(UI のボタンなど)からのシーン切り替え。メニューから選んだときと同じ手順を通る。
        // ※Play を止めるので、コンポーネント実行の途中からは呼ばないこと(SceneManager::Update の先頭から呼ばれる)
        // Play 中だった場合は、切り替え先でも Play を続ける。
        void RequestFromGame(SceneID id, const std::string& dataScenePath = std::string()) { Request(id, dataScenePath, true); }

        // データシーンを開く(Project ウィンドウのダブルクリックから)。メニューから選んだときと同じ手順を通る
        void RequestDataScene(const std::string& path) { Request(SceneID::Data, path); }

        // ImGui::BeginMainMenuBar() の中で呼ぶ
        void DrawMenu();

        // ImGui::EndMainMenuBar() の後(メニューの外)で毎フレーム呼ぶ。確認ダイアログの描画
        void DrawPopup();

    private:
        static constexpr const char* kPopupName = "Unsaved Changes##SceneSwitch";

        // keepPlaying : 今 Play 中なら、切り替え先でも Play を続ける(ゲーム中からの切り替え用)
        void Request(SceneID id, const std::string& dataScenePath, bool keepPlaying = false);

    public:
        // 今のシーンを、確認なしで最初から作り直す(SceneEditor の Stop から使う)
        void ReloadCurrent() {
            if (requestChange_ && current_ != SceneID::None) requestChange_(current_, currentPath_);
        }

    private:

        void Commit() {
            if (requestChange_) requestChange_(pending_, pendingPath_);
        }

        std::string NameOf(SceneID id, const std::string& dataScenePath) const;

        std::vector<SceneInfo> scenes_;
        std::function<void(SceneID, const std::string&)> requestChange_;
        SceneID current_ = SceneID::None;
        SceneID pending_ = SceneID::None;
        std::string currentPath_;       // データシーンのときのファイル
        std::string pendingPath_;
        bool openPopup_ = false;
        bool resumePlay_ = false;       // 切り替えが終わったら Play を始める
    };

} // namespace EGGEngine

#endif