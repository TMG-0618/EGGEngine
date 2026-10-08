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
#ifdef _DEBUG

#include <functional>
#include <string>
#include <vector>

#include "externals/imgui/imgui.h"
#include "SceneID.h"
#include "SceneEditor.h"
#include "EGGEngine/SceneManager/SceneManager.h"

namespace EGGEngine {

    class SceneSwitcher {
    public:
        struct SceneInfo {
            SceneID id;
            std::string name;
        };

        static SceneSwitcher* GetInstance() {
            static SceneSwitcher instance;
            return &instance;
        }

        // シーン一覧と、切り替え要求の呼び出し先(SceneManager::RequestChange)を登録
        // requestChange の第2引数は、データシーン(SceneID::Data)のときのファイルパス(それ以外は空)
        void SetScenes(std::vector<SceneInfo> scenes, std::function<void(SceneID, const std::string&)> requestChange) {
            scenes_ = std::move(scenes);
            requestChange_ = std::move(requestChange);
        }

        // シーンが切り替わったときに SceneManager から呼ぶ
        void SetCurrent(SceneID id, const std::string& dataScenePath = std::string()) {
            current_ = id;
            currentPath_ = dataScenePath;
            // ゲーム中からの切り替えだった場合: 新しいシーンをそのまま Play 状態にする
            // (この時点で新しいシーンの Initialize は終わっていて、SceneEditor にシーンが渡されている)
            if (resumePlay_) {
                resumePlay_ = false;
                SceneEditor::GetInstance()->Play();
            }
        }
        SceneID GetCurrent() const { return current_; }
        // 今開いているシーンの名前(メニューに出ているもの)
        std::string GetCurrentName() const { return NameOf(current_, currentPath_); }
        // 今 Play 中なら、次にシーンが切り替わった後も Play を続けるよう予約する
        // (エディタを隠している(F12)間のゲーム中の切り替え用。SceneManager が切り替えの直前に呼ぶ)
        void KeepPlayingAfterSwitch() { resumePlay_ = SceneEditor::GetInstance()->IsPlaying(); }
        // 今開いているデータシーンのファイル(データシーンでなければ空)
        const std::string& GetCurrentDataScenePath() const { return currentPath_; }

        // ゲーム中(UI のボタンなど)からのシーン切り替え。メニューから選んだときと同じ手順を通る。
        // ※Play を止めるので、コンポーネント実行の途中からは呼ばないこと(SceneManager::Update の先頭から呼ばれる)
        // Play 中だった場合は、切り替え先でも Play を続ける。
        void RequestFromGame(SceneID id, const std::string& dataScenePath = std::string()) { Request(id, dataScenePath, true); }

        // データシーンを開く(Project ウィンドウのダブルクリックから)。メニューから選んだときと同じ手順を通る
        void RequestDataScene(const std::string& path) { Request(SceneID::Data, path); }

        // ImGui::BeginMainMenuBar() の中で呼ぶ
        void DrawMenu() {
            if (scenes_.empty()) return;

            if (ImGui::BeginMenu("Scene")) {
                for (const auto& s : scenes_) {
                    const bool isCurrent = (s.id == current_);
                    if (ImGui::MenuItem(s.name.c_str(), nullptr, isCurrent) && !isCurrent) {
                        Request(s.id, std::string());
                    }
                }
                // データシーン(Project ウィンドウの「+」→ Scene で作ったもの)
                const std::vector<SceneManager::DataSceneInfo> dataScenes = SceneManager::GetDataScenes();
                if (!dataScenes.empty()) {
                    ImGui::Separator();
                    for (const auto& s : dataScenes) {
                        const bool isCurrent = (current_ == SceneID::Data && s.path == currentPath_);
                        ImGui::PushID(s.path.c_str());
                        if (ImGui::MenuItem(s.name.c_str(), nullptr, isCurrent) && !isCurrent) {
                            Request(SceneID::Data, s.path);
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Reload Current Scene")) Request(current_, currentPath_);
                ImGui::EndMenu();
            }
            ImGui::TextDisabled("  Scene: %s", NameOf(current_, currentPath_).c_str());
        }

        // ImGui::EndMainMenuBar() の後(メニューの外)で毎フレーム呼ぶ。確認ダイアログの描画
        void DrawPopup() {
            if (openPopup_) {
                ImGui::OpenPopup(kPopupName);
                openPopup_ = false;
            }

            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            if (ImGui::BeginPopupModal(kPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("現在のシーンに未保存の変更があります。");
                ImGui::Text("切り替え先: %s", NameOf(pending_, pendingPath_).c_str());
                ImGui::Separator();

                if (ImGui::Button("保存して切り替え")) {
                    SceneEditor::GetInstance()->Save();
                    Commit();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("破棄して切り替え")) {
                    Commit();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("キャンセル")) {
                    resumePlay_ = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }

    private:
        static constexpr const char* kPopupName = "Unsaved Changes##SceneSwitch";

        // keepPlaying : 今 Play 中なら、切り替え先でも Play を続ける(ゲーム中からの切り替え用)
        void Request(SceneID id, const std::string& dataScenePath, bool keepPlaying = false) {
            pending_ = id;
            pendingPath_ = dataScenePath;
            resumePlay_ = keepPlaying && SceneEditor::GetInstance()->IsPlaying();
            // Play 中なら編集状態に戻してから判断する(Play 中の動いた後の状態を「変更」と誤認しないため)
            SceneEditor::GetInstance()->Stop();

            if (SceneEditor::GetInstance()->HasUnsavedChanges()) {
                openPopup_ = true;        // 確認ダイアログへ(メニューの外で開く)
            } else {
                Commit();
            }
        }

        void Commit() {
            if (requestChange_) requestChange_(pending_, pendingPath_);
        }

        std::string NameOf(SceneID id, const std::string& dataScenePath) const {
            if (id == SceneID::Data) return SceneManager::DataSceneName(dataScenePath);
            for (const auto& s : scenes_) {
                if (s.id == id) return s.name;
            }
            return "?";
        }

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