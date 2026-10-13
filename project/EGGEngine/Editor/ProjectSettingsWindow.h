#pragma once
// ============================================================
// ProjectSettingsWindow : メニューバーの「Project」メニューと、「Project Settings」ウィンドウ
//   ・Start Scene : exe / Release ビルドで最初に開くシーンを選ぶ
//                   (コードのシーンと、Project ウィンドウで作ったデータシーンの両方から選べる)
//   変更はその場で resources/ProjectSettings.json に保存される。
//   実際に使われるのは起動時(SceneManager::InitializeWithProjectSettings)。
// ============================================================
#ifdef EGG_EDITOR

#include <string>
#include <vector>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Editor/SceneSwitcher.h"

namespace EGGEngine {

    class ProjectSettingsWindow {
    public:
        static ProjectSettingsWindow* GetInstance() {
            static ProjectSettingsWindow instance;
            return &instance;
        }

        // ImGui::BeginMainMenuBar() の中で呼ぶ
        void DrawMenu() {
            if (ImGui::BeginMenu("Project")) {
                if (ImGui::MenuItem("Project Settings...")) open_ = true;
                ImGui::EndMenu();
            }
        }

        // ImGui::EndMainMenuBar() の後(メニューの外)で毎フレーム呼ぶ
        void Draw() {
            if (!open_) return;
            ImGui::SetNextWindowSize(ImVec2(520.0f, 260.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("Project Settings", &open_)) { ImGui::End(); return; }

            ProjectSettings& settings = ProjectSettings::Get();
            bool changed = false;

            ImGui::TextUnformatted("Start Scene");
            ImGui::TextDisabled("exe / Release ビルドで最初に開くシーン");

            // 選択肢: 未設定 / コードのシーン / データシーン
            const std::string preview = settings.startScene.empty() ? std::string(kUnsetLabel) : settings.startScene;
            if (ImGui::BeginCombo("##StartScene", preview.c_str())) {
                if (ImGui::Selectable(kUnsetLabel, settings.startScene.empty())) {
                    settings.startScene.clear();
                    settings.startScenePath.clear();
                    changed = true;
                }
                ImGui::Separator();
                for (const std::string& name : SceneManager::GetCodeSceneNames()) {
                    const bool selected = settings.startScenePath.empty() && settings.startScene == name;
                    if (ImGui::Selectable(name.c_str(), selected)) {
                        settings.startScene = name;
                        settings.startScenePath.clear();
                        changed = true;
                    }
                }
                const std::vector<SceneManager::DataSceneInfo> dataScenes = SceneManager::GetDataScenes();
                if (!dataScenes.empty()) ImGui::Separator();
                for (const auto& scene : dataScenes) {
                    ImGui::PushID(scene.path.c_str());
                    if (ImGui::Selectable(scene.name.c_str(), settings.startScenePath == scene.path)) {
                        settings.startScene = scene.name;
                        settings.startScenePath = scene.path;
                        changed = true;
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", scene.path.c_str());
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button("今開いているシーンにする")) {
                SceneSwitcher* switcher = SceneSwitcher::GetInstance();
                const std::string name = switcher->GetCurrentName();
                if (!name.empty() && name != "?") {
                    settings.startScene = name;
                    settings.startScenePath = switcher->GetCurrentDataScenePath();
                    changed = true;
                }
            }

            // 選んだシーンが今も存在するか(名前を変えた / ファイルを消した場合の警告)
            if (!settings.startScene.empty()) {
                SceneID id = SceneID::None;
                std::string path;
                if (SceneManager::ResolveScene(settings.startScene, settings.startScenePath, id, path)) {
                    if (!path.empty()) ImGui::TextDisabled("%s", path.c_str());
                } else {
                    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f),
                        "このシーンが見つかりません。起動時は main.cpp で指定したシーンが開きます。");
                }
            } else {
                ImGui::TextDisabled("未設定のときは、main.cpp で指定したシーンが開きます。");
            }

            ImGui::Spacing();
            changed |= ImGui::Checkbox("エディタ (Debug ビルド) の起動時も Start Scene から始める", &settings.useStartSceneInEditor);
            ImGui::TextDisabled("オフのときは、エディタは main.cpp で指定したシーンから始まります。");

            if (changed) saveFailed_ = !settings.Save();
            ImGui::Separator();
            if (saveFailed_) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "保存できませんでした: %s", ProjectSettings::kFilePath);
            else ImGui::TextDisabled("変更はすぐ %s に保存されます。次回の起動から有効です。", ProjectSettings::kFilePath);

            ImGui::End();
        }

    private:
        static constexpr const char* kUnsetLabel = "(未設定)";

        bool open_ = false;
        bool saveFailed_ = false;
    };

} // namespace EGGEngine

#endif
