#pragma once
// ============================================================
// SceneSwitcher : メニューバーの「Scene」メニュー
//   - 現在のシーン名を常に表示
//   - シーン一覧から選んで切り替え / 現在のシーンを再読み込み
//   - 編集中のシーンに未保存の変更があれば、保存 / 破棄 / キャンセルを確認する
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
        void SetScenes(std::vector<SceneInfo> scenes, std::function<void(SceneID)> requestChange) {
            scenes_ = std::move(scenes);
            requestChange_ = std::move(requestChange);
        }

        // シーンが切り替わったときに SceneManager から呼ぶ
        void SetCurrent(SceneID id) { current_ = id; }
        SceneID GetCurrent() const { return current_; }

        // ImGui::BeginMainMenuBar() の中で呼ぶ
        void DrawMenu() {
            if (scenes_.empty()) return;

            if (ImGui::BeginMenu("Scene")) {
                for (const auto& s : scenes_) {
                    const bool isCurrent = (s.id == current_);
                    if (ImGui::MenuItem(s.name.c_str(), nullptr, isCurrent) && !isCurrent) {
                        Request(s.id);
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Reload Current Scene")) Request(current_);
                ImGui::EndMenu();
            }
            ImGui::TextDisabled("  Scene: %s", NameOf(current_));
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
                ImGui::Text("切り替え先: %s", NameOf(pending_));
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
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }

    private:
        static constexpr const char* kPopupName = "Unsaved Changes##SceneSwitch";

        void Request(SceneID id) {
            pending_ = id;
            // Play 中なら編集状態に戻してから判断する(Play 中の動いた後の状態を「変更」と誤認しないため)
            SceneEditor::GetInstance()->Stop();

            if (SceneEditor::GetInstance()->HasUnsavedChanges()) {
                openPopup_ = true;        // 確認ダイアログへ(メニューの外で開く)
            } else {
                Commit();
            }
        }

        void Commit() {
            if (requestChange_) requestChange_(pending_);
        }

        const char* NameOf(SceneID id) const {
            for (const auto& s : scenes_) {
                if (s.id == id) return s.name.c_str();
            }
            return "?";
        }

        std::vector<SceneInfo> scenes_;
        std::function<void(SceneID)> requestChange_;
        SceneID current_ = SceneID::None;
        SceneID pending_ = SceneID::None;
        bool openPopup_ = false;
    };

} // namespace EGGEngine

#endif