#pragma once
// ============================================================
// ProjectSettingsWindow : メニューバーの「Project」メニューと、「Project Settings」ウィンドウ
//   ・Start Scene : exe / Release ビルドで最初に開くシーンを選ぶ
//                   (コードのシーンと、Project ウィンドウで作ったデータシーンの両方から選べる)
//   変更はその場で resources/ProjectSettings.json に保存される。
//   実際に使われるのは起動時(SceneManager::InitializeWithProjectSettings)。
// ============================================================
#ifdef EGG_EDITOR

#include <cstdio>
#include <string>
#include <vector>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Editor/SceneSwitcher.h"
#include "EGGEngine/SceneManager/EngineScreens.h"
#include "EGGEngine/Core/BootSplash.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/UI/UIPlatform.h"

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
            ImGui::SetNextWindowSize(ImVec2(560.0f, 620.0f), ImGuiCond_FirstUseEver);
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

            ImGui::Spacing();
            changed |= DrawBootScreen(settings.bootScreen);
            changed |= DrawLoadingScreen(settings.loadingScreen);

            if (changed) saveFailed_ = !settings.Save();
            ImGui::Separator();
            if (saveFailed_) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "保存できませんでした: %s", ProjectSettings::kFilePath);
            else ImGui::TextDisabled("変更はすぐ %s に保存されます (Start Scene は次回の起動から、画面の設定はすぐ有効)。", ProjectSettings::kFilePath);

            ImGui::End();
        }

    private:
        static constexpr const char* kUnsetLabel = "(未設定)";

        // 起動画面 (ロゴ)
        static bool DrawBootScreen(BootScreenSettings& s) {
            if (!ImGui::CollapsingHeader("Boot Screen (起動画面)", ImGuiTreeNodeFlags_DefaultOpen)) return false;
            ImGui::PushID("BootScreen");
            bool changed = false;
            ImGui::TextDisabled("Release (exe) : 真っ暗な画面で卵が割れて EGG ENGINE が出る起動演出 → 暗転が明けてゲーム");
            ImGui::TextDisabled("エディタ : ゲームのウィンドウより先に小さいウィンドウを出し、準備の進み具合をゲージで見せる");
            changed |= ImGui::Checkbox("使う", &s.enabled);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("エディタの起動時も出す", &s.showInEditor);
            ImGuiPropertyVisitor picker;
            picker.Asset("Logo", s.logo, UIPlatform::kImageExtensions);
            changed |= picker.Changed();
            changed |= ImGui::ColorEdit3("Background", s.background);
            ImGui::SetItemTooltip("Release の起動演出 (暗転) と、エディタの起動画面の両方の背景の色");
            changed |= ImGui::ColorEdit3("Accent (ゲージ)", s.accent);
            changed |= ImGui::DragFloat("Complete! を見せる秒数", &s.completeHold, 0.01f, 0.0f, 5.0f, "%.2f");
            changed |= ImGui::DragFloat("暗転が明ける秒数 (Release)", &s.fadeOut, 0.01f, 0.0f, 5.0f, "%.2f");
            if (ImGui::Button("起動演出をプレビュー (Release)")) EngineScreens::Get()->PreviewBootIntro();
            ImGui::SetItemTooltip("Game View に出ます。キー / クリックでロゴが消える所まで飛ばせます");
            ImGui::SameLine();
            if (ImGui::Button("起動画面をプレビュー (エディタ)")) BootSplash::Preview();
            ImGui::SetItemTooltip("別のウィンドウで、ゲージが進むふりをします");
            ImGui::PopID();
            return changed;
        }

        // ローディング画面
        static bool DrawLoadingScreen(LoadingScreenSettings& s) {
            if (!ImGui::CollapsingHeader("Loading Screen (ローディング画面)", ImGuiTreeNodeFlags_DefaultOpen)) return false;
            ImGui::PushID("LoadingScreen");
            bool changed = false;
            ImGui::TextDisabled("シーンを切り替えるとき、読み込みに時間がかかったら出す");
            changed |= ImGui::Checkbox("使う", &s.enabled);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("エディタでも出す", &s.showInEditor);
            changed |= ImGui::DragFloat("Show Delay (秒)", &s.showDelay, 0.01f, 0.0f, 5.0f, "%.2f");
            ImGui::SetItemTooltip("この秒数より早く読み終わったら出さない (一瞬だけ出てちらつかないように)");
            changed |= ImGui::DragFloat("Fade Out (秒)", &s.fadeOut, 0.01f, 0.0f, 5.0f, "%.2f");
            ImGuiPropertyVisitor picker;
            picker.Asset("Background Image", s.image, UIPlatform::kImageExtensions);
            changed |= picker.Changed();
            if (!s.image.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) { s.image.clear(); changed = true; }
            }
            changed |= ImGui::ColorEdit4("Background", s.background);
            ImGui::SetItemTooltip("画像が無いときの色 (画像があるときは A だけ使う)");
            char text[128];
            std::snprintf(text, sizeof(text), "%s", s.text.c_str());
            if (ImGui::InputText("Text", text, sizeof(text))) { s.text = text; changed = true; }
            changed |= ImGui::ColorEdit4("Text Color", s.textColor);
            changed |= ImGui::ColorEdit3("Accent (印・バー)", s.accent);
            changed |= ImGui::Checkbox("くるくる回る印", &s.showSpinner);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("進み具合のバー", &s.showProgress);
            ImGui::SetItemTooltip("読み込んだ画像・モデル・音の数で進む。2 回目からは、前にそのシーンを読んだときの数から割合を出す");
            // ヒント (1 行に 1 つ)
            std::string joined;
            for (size_t i = 0; i < s.tips.size(); ++i) { if (i) joined += '\n'; joined += s.tips[i]; }
            char tips[2048];
            std::snprintf(tips, sizeof(tips), "%s", joined.c_str());
            if (ImGui::InputTextMultiline("Tips (1 行に 1 つ)", tips, sizeof(tips), ImVec2(0.0f, ImGui::GetTextLineHeight() * 4.0f))) {
                s.tips.clear();
                std::string line;
                for (const char* c = tips;; ++c) {
                    if (*c == '\n' || *c == '\0') { if (!line.empty()) s.tips.push_back(line); line.clear(); if (!*c) break; }
                    else if (*c != '\r') line += *c;
                }
                changed = true;
            }
            if (ImGui::Button("Preview##Loading")) EngineScreens::Get()->PreviewLoading(2.5f);
            ImGui::SameLine();
            ImGui::TextDisabled("Game View に出ます (読み込みのふりを 2.5 秒)");
            ImGui::PopID();
            return changed;
        }

        bool open_ = false;
        bool saveFailed_ = false;
    };

} // namespace EGGEngine

#endif
