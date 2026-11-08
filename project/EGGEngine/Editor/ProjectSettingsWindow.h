#pragma once
// ============================================================
// ProjectSettingsWindow : メニューバーの「Project」メニューと、「Project Settings」ウィンドウ
//   ・Start Scene : exe / Release ビルドで最初に開くシーンを選ぶ
//                   (コードのシーンと、Project ウィンドウで作ったデータシーンの両方から選べる)
//   ・Boot Screen の「エンブレム前の演出」: 起動演出の前に出す画面 (最大 3 つ) を「Boot Pre-Screens」ウィンドウで作る
//   ・Launcher / Icon : ランチャーで出すプレビューの画像 (空 = Start Scene を Play したときの最初の画面を自動で撮る) と、
//                       exe・ウィンドウのアイコン (exe にはパッケージ化のときに書き込む)
//   変更はその場で resources/ProjectSettings/ProjectSettings.json に保存される。
//   実際に使われるのは起動時(SceneManager::InitializeWithProjectSettings)。
// ============================================================
#ifdef EGG_EDITOR

#include <algorithm>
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
#include "EGGEngine/Editor/LauncherPreview.h"
#include "EGGEngine/Core/ProjectPaths.h"

namespace EGGEngine {

    // ============================================================
    // BootPreScreenWindow : エンブレム (起動演出) の前に出す画面を作るウィンドウ
    //   画面ごとに : フェードイン / 見せる / フェードアウトの秒数、背景、文字、3D モデル、カメラ、ライト
    //   プレビュー : Game View に流す。「Game View に出したまま編集」で、フェードしきった絵を見ながら直せる
    // ============================================================
    class BootPreScreenWindow {
    public:
        static BootPreScreenWindow* GetInstance() {
            static BootPreScreenWindow instance;
            return &instance;
        }
        void Open(int index = -1) {
            open_ = true;
            if (index >= 0) selectRequest_ = index;
        }

        void Draw() {
            if (!open_) return;
            ImGui::SetNextWindowSize(ImVec2(620.0f, 720.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("Boot Pre-Screens (エンブレム前の演出)", &open_)) { ImGui::End(); return; }
            ProjectSettings& settings = ProjectSettings::Get();
            auto& screens = settings.bootScreen.preScreens;
            bool changed = false;

            ImGui::TextDisabled("Release (exe) の起動演出 (エンブレム) の前に、上から順に出します (最大 %d つ)", BootScreenSettings::kMaxPreScreens);
            ImGui::TextDisabled("1 つの画面 = フェードイン → 見せる → フェードアウト。文字と 3D モデルを置けます");
            if (!settings.bootScreen.enabled) ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Boot Screen の「使う」がオフなので、出ません");

            const bool full = static_cast<int>(screens.size()) >= BootScreenSettings::kMaxPreScreens;
            ImGui::BeginDisabled(full);
            if (ImGui::Button("+ 演出を追加")) { AddScreen(screens); selectRequest_ = static_cast<int>(screens.size()) - 1; changed = true; }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("%d / %d", static_cast<int>(screens.size()), BootScreenSettings::kMaxPreScreens);
            ImGui::SameLine();
            ImGui::BeginDisabled(screens.empty());
            if (ImGui::Button("全部プレビュー")) EngineScreens::Get()->PreviewPreScreen(-1);
            ImGui::EndDisabled();

            int removeIndex = -1, moveFrom = -1, moveTo = -1;
            if (!screens.empty() && ImGui::BeginTabBar("PreScreens")) {
                for (int i = 0; i < static_cast<int>(screens.size()); ++i) {
                    BootPreScreen& s = screens[i];
                    char label[96];
                    std::snprintf(label, sizeof(label), "%d. %s###PreScreen%d", i + 1, s.name.c_str(), i);
                    ImGuiTabItemFlags flags = 0;
                    if (selectRequest_ == i) { flags |= ImGuiTabItemFlags_SetSelected; selectRequest_ = -1; }
                    if (!ImGui::BeginTabItem(label, nullptr, flags)) continue;
                    current_ = i;
                    ImGui::PushID(i);
                    // ---- 並び・プレビュー ----
                    if (ImGui::Button("この演出をプレビュー")) EngineScreens::Get()->PreviewPreScreen(i);
                    ImGui::SameLine();
                    ImGui::Checkbox("Game View に出したまま編集", &hold_);
                    ImGui::SetItemTooltip("フェードしきった絵を Game View に出し続けます (直すとすぐ反映)");
                    ImGui::BeginDisabled(i == 0);
                    if (ImGui::SmallButton("<- 前へ")) { moveFrom = i; moveTo = i - 1; }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::BeginDisabled(i + 1 >= static_cast<int>(screens.size()));
                    if (ImGui::SmallButton("後ろへ ->")) { moveFrom = i; moveTo = i + 1; }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::SmallButton("この演出を消す")) removeIndex = i;

                    changed |= DrawScreen(s);
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            if (removeIndex >= 0) { screens.erase(screens.begin() + removeIndex); changed = true; }
            if (moveFrom >= 0) { std::swap(screens[moveFrom], screens[moveTo]); selectRequest_ = moveTo; changed = true; }
            if (current_ >= static_cast<int>(screens.size())) current_ = static_cast<int>(screens.size()) - 1;
            if (hold_ && current_ >= 0) EngineScreens::Get()->HoldPreScreen(current_);

            if (changed) saveFailed_ = !settings.Save();
            ImGui::Separator();
            if (saveFailed_) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "保存できませんでした: %s", ProjectSettings::kFilePath);
            else ImGui::TextDisabled("変更はすぐ %s に保存されます", ProjectSettings::kFilePath);
            ImGui::End();
        }

    private:
        static constexpr int kMaxTexts = 8;
        static constexpr int kMaxModels = 8;
        static constexpr const char* kModelExtensions = ".obj;.fbx;.gltf;.glb";

        static void AddScreen(std::vector<BootPreScreen>& screens) {
            BootPreScreen screen;
            screen.name = screens.empty() ? "Notice" : "Screen " + std::to_string(screens.size() + 1);
            screen.texts.push_back(BootPreScreenText{});     // 例 : 「キーボード・ゲームパッドのどちらでも遊べます」
            screens.push_back(screen);
        }

        static bool InputString(const char* label, std::string& value, bool multiline = false) {
            char buffer[1024];
            std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
            const bool edited = multiline
                ? ImGui::InputTextMultiline(label, buffer, sizeof(buffer), ImVec2(0.0f, ImGui::GetTextLineHeight() * 3.5f))
                : ImGui::InputText(label, buffer, sizeof(buffer));
            if (edited) value = buffer;
            return edited;
        }

        static bool DrawScreen(BootPreScreen& s) {
            bool changed = false;
            changed |= InputString("名前", s.name);
            changed |= ImGui::Checkbox("使う", &s.enabled);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("キー / クリックで飛ばせる", &s.skippable);

            // ---- 時間の振り分け ----
            ImGui::SeparatorText("時間 (秒)");
            changed |= ImGui::DragFloat("フェードイン", &s.fadeIn, 0.01f, 0.0f, 10.0f, "%.2f");
            changed |= ImGui::DragFloat("見せる", &s.hold, 0.01f, 0.0f, 30.0f, "%.2f");
            changed |= ImGui::DragFloat("フェードアウト", &s.fadeOut, 0.01f, 0.0f, 10.0f, "%.2f");
            ImGui::TextDisabled("合計 %.2f 秒", s.Length());

            // ---- 背景 ----
            ImGui::SeparatorText("背景");
            changed |= ImGui::ColorEdit3("色", s.background);
            {
                ImGuiPropertyVisitor picker;
                picker.Asset("画像", s.image, UIPlatform::kImageExtensions);
                changed |= picker.Changed();
                if (!s.image.empty()) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("x##image")) { s.image.clear(); changed = true; }
                }
            }
            ImGui::TextDisabled("フェードは、Boot Screen の Background の色から / へ (エンブレムとつながる)");

            // ---- 文字 ----
            if (ImGui::CollapsingHeader("文字", ImGuiTreeNodeFlags_DefaultOpen)) {
                int remove = -1;
                for (int i = 0; i < static_cast<int>(s.texts.size()); ++i) {
                    BootPreScreenText& t = s.texts[i];
                    ImGui::PushID(i);
                    ImGui::Separator();
                    changed |= InputString("文字", t.text, true);
                    changed |= ImGui::DragFloat2("位置 (中心)", t.position, 1.0f, -200.0f, 1480.0f, "%.0f");
                    ImGui::SetItemTooltip("画面は 1280 x 720 (左上が 0, 0)。真ん中は 640, 360");
                    changed |= ImGui::DragFloat("大きさ", &t.size, 0.5f, 4.0f, 300.0f, "%.0f");
                    changed |= ImGui::ColorEdit4("色##text", t.color);
                    changed |= ImGui::Checkbox("太字", &t.bold);
                    ImGui::SameLine();
                    const char* aligns[] = { "左揃え", "中央揃え", "右揃え" };
                    ImGui::SetNextItemWidth(120.0f);
                    changed |= ImGui::Combo("##align", &t.align, aligns, 3);
                    ImGuiPropertyVisitor picker;
                    picker.Asset("フォントファイル", t.fontFile, UIPlatform::kFontExtensions);
                    changed |= picker.Changed();
                    if (!t.fontFile.empty()) {
                        ImGui::SameLine();
                        if (ImGui::SmallButton("x##font")) { t.fontFile.clear(); changed = true; }
                    } else {
                        changed |= InputString("フォント名", t.font);
                    }
                    if (ImGui::SmallButton("この文字を消す")) remove = i;
                    ImGui::PopID();
                }
                if (remove >= 0) { s.texts.erase(s.texts.begin() + remove); changed = true; }
                ImGui::BeginDisabled(static_cast<int>(s.texts.size()) >= kMaxTexts);
                if (ImGui::Button("+ 文字を追加")) { BootPreScreenText t; t.text = "Text"; s.texts.push_back(t); changed = true; }
                ImGui::EndDisabled();
            }

            // ---- 3D モデル ----
            if (ImGui::CollapsingHeader("3D モデル", ImGuiTreeNodeFlags_DefaultOpen)) {
                int remove = -1;
                for (int i = 0; i < static_cast<int>(s.models.size()); ++i) {
                    BootPreScreenModel& m = s.models[i];
                    ImGui::PushID(1000 + i);
                    ImGui::Separator();
                    ImGuiPropertyVisitor picker;
                    picker.Asset("モデル", m.model, kModelExtensions);
                    changed |= picker.Changed();
                    changed |= ImGui::DragFloat3("位置", m.position, 0.01f);
                    changed |= ImGui::DragFloat3("回転 (度)", m.rotation, 0.5f);
                    changed |= ImGui::DragFloat("大きさ##model", &m.scale, 0.01f, 0.001f, 100.0f);
                    changed |= ImGui::DragFloat("回す速さ (度/秒)", &m.spin, 1.0f, -720.0f, 720.0f, "%.0f");
                    changed |= ImGui::ColorEdit4("色##model", m.color);
                    if (ImGui::SmallButton("このモデルを消す")) remove = i;
                    ImGui::PopID();
                }
                if (remove >= 0) { s.models.erase(s.models.begin() + remove); changed = true; }
                ImGui::BeginDisabled(static_cast<int>(s.models.size()) >= kMaxModels);
                if (ImGui::Button("+ モデルを追加")) { s.models.push_back(BootPreScreenModel{}); changed = true; }
                ImGui::EndDisabled();
                if (ImGui::TreeNode("カメラ・ライト")) {
                    changed |= ImGui::DragFloat3("カメラの位置", s.cameraPosition, 0.01f);
                    changed |= ImGui::DragFloat3("カメラが見る所", s.cameraTarget, 0.01f);
                    changed |= ImGui::SliderFloat("画角 (縦, rad)", &s.cameraFov, 0.1f, 1.5f);
                    changed |= ImGui::DragFloat3("ライトの向き", s.lightDirection, 0.01f, -1.0f, 1.0f);
                    changed |= ImGui::DragFloat("ライトの強さ", &s.lightIntensity, 0.01f, 0.0f, 10.0f);
                    changed |= ImGui::SliderFloat("暗い面の明るさ", &s.lightAmbient, 0.0f, 1.0f);
                    ImGui::TreePop();
                }
            }
            return changed;
        }

        bool open_ = false;
        bool hold_ = false;
        bool saveFailed_ = false;
        int current_ = -1;
        int selectRequest_ = -1;
    };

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
            BootPreScreenWindow::GetInstance()->Draw();     // 別ウィンドウ (Project Settings を閉じても開いたまま)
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
                        "このシーンが見つかりません。起動時はシーンデータの最初の物 (DemoScene があればそれ) が開きます。");
                }
            } else {
                ImGui::TextDisabled("未設定のときは、シーンデータの最初の物 (DemoScene があればそれ) が開きます。");
            }

            ImGui::Spacing();
            changed |= ImGui::Checkbox("エディタ (Debug ビルド) の起動時も Start Scene から始める", &settings.useStartSceneInEditor);
            ImGui::TextDisabled("オフのときは、エディタはシーンデータの最初の物 (DemoScene があればそれ) から始まります。");

            ImGui::Spacing();
            changed |= DrawBootScreen(settings.bootScreen);
            changed |= DrawLoadingScreen(settings.loadingScreen);
            changed |= DrawLauncherAndIcon(settings);

            if (changed) saveFailed_ = !settings.Save();
            ImGui::Separator();
            if (saveFailed_) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "保存できませんでした: %s", ProjectSettings::kFilePath);
            else ImGui::TextDisabled("変更はすぐ %s に保存されます (Start Scene は次回の起動から、画面の設定はすぐ有効)。", ProjectSettings::kFilePath);

            ImGui::End();
        }

    private:
        static constexpr const char* kUnsetLabel = "(未設定)";

        // ランチャーのプレビューと、exe / ウィンドウのアイコン
        static bool DrawLauncherAndIcon(ProjectSettings& s) {
            if (!ImGui::CollapsingHeader("Launcher / Icon (ランチャーのプレビュー・アイコン)", ImGuiTreeNodeFlags_DefaultOpen)) return false;
            bool changed = false;
            static LauncherPreview::PreviewImage previewImage;
            static LauncherPreview::PreviewImage iconImage;

            ImGui::TextUnformatted("ランチャーのプレビュー");
            ImGui::TextDisabled("ランチャーでこのプロジェクトにカーソルを合わせたときに出す画像");
            ImGuiPropertyVisitor picker;
            picker.Asset("Preview Image", s.launcherPreviewImage, UIPlatform::kImageExtensions);
            changed |= picker.Changed();
            if (s.launcherPreviewImage.empty()) {
                ImGui::TextWrapped("空のとき (自動) : Start Scene を Play すると、ゲーム用カメラの最初の位置・向きから見た画面を %s に撮ります。",
                    ProjectSettings::kAutoPreviewPath);
            }
            if (ImGui::Button("今の Game View を撮って、プレビューにする")) {
                LauncherPreview::Request(LauncherPreview::kManualPreviewPath);
                s.launcherPreviewImage = LauncherPreview::kManualPreviewPath;
                changed = true;
            }
            ImGui::SetItemTooltip("今 Game View に映っている画面を %s に保存して、それを使います (git に上がるので、チームの人のランチャーにも出ます)",
                LauncherPreview::kManualPreviewPath);
            if (!s.launcherPreviewImage.empty()) {
                ImGui::SameLine();
                if (ImGui::Button("自動に戻す")) { s.launcherPreviewImage.clear(); changed = true; }
            }
            if (!LauncherPreview::LastMessage().empty()) ImGui::TextDisabled("%s", LauncherPreview::LastMessage().c_str());
            {
                const std::filesystem::path file = LauncherPreview::FindPreviewFile(ProjectPaths::ProjectRoot());
                const ImTextureID texture = previewImage.Get(file);
                if (texture) {
                    const float width = (std::min)(ImGui::GetContentRegionAvail().x, 320.0f);
                    ImGui::Image(texture, ImVec2(width, width / previewImage.Aspect()));
                } else {
                    ImGui::TextDisabled("(まだプレビューがありません)");
                }
            }

            ImGui::Spacing();
            ImGui::TextUnformatted("アイコン");
            ImGui::TextDisabled("exe とウィンドウのアイコン (.png / .ico / .jpg。正方形がよい。256 x 256 以上がおすすめ)");
            ImGuiPropertyVisitor iconPicker;
            iconPicker.Asset("App Icon", s.appIcon, ".png;.ico;.jpg;.jpeg;.bmp");
            changed |= iconPicker.Changed();
            if (!s.appIcon.empty()) {
                const ImTextureID texture = iconImage.Get(ProjectPaths::FromUtf8(s.appIcon));
                if (texture) {
                    ImGui::Image(texture, ImVec2(64.0f, 64.0f));
                    ImGui::SameLine();
                    ImGui::Image(texture, ImVec2(32.0f, 32.0f));
                    ImGui::SameLine();
                    ImGui::Image(texture, ImVec2(16.0f, 16.0f));
                }
                ImGui::TextDisabled("exe のファイルには、パッケージ化のときに書き込みます。ゲームのウィンドウにも付きます");
            }
            return changed;
        }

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
            changed |= ImGui::Checkbox("キーで飛ばせる (Release)", &s.skippable);
            ImGui::SetItemTooltip("オフにすると、Release のエンブレムの演出をキー / クリック / パッドのボタンで飛ばせず、最後まで流す\n(プレビューはいつでも飛ばせる)");
            if (ImGui::Button("起動演出をプレビュー (Release)")) EngineScreens::Get()->PreviewBootIntro();
            ImGui::SetItemTooltip("Game View に出ます。キー / クリックでロゴが消える所まで飛ばせます");
            ImGui::SameLine();
            if (ImGui::Button("起動画面をプレビュー (エディタ)")) BootSplash::Preview();
            ImGui::SetItemTooltip("別のウィンドウで、ゲージが進むふりをします");

            // ---- エンブレムの前に出す画面 ----
            ImGui::SeparatorText("エンブレム前の演出");
            ImGui::TextDisabled("起動演出 (エンブレム) の前に、フェードイン → 見せる → フェードアウトする画面を出す (最大 %d つ)",
                BootScreenSettings::kMaxPreScreens);
            for (int i = 0; i < static_cast<int>(s.preScreens.size()); ++i) {
                BootPreScreen& screen = s.preScreens[i];
                ImGui::PushID(i);
                changed |= ImGui::Checkbox("##enabled", &screen.enabled);
                ImGui::SameLine();
                ImGui::Text("%d. %s  (%.1f + %.1f + %.1f 秒)", i + 1, screen.name.c_str(), screen.fadeIn, screen.hold, screen.fadeOut);
                ImGui::SameLine();
                if (ImGui::SmallButton("編集")) BootPreScreenWindow::GetInstance()->Open(i);
                ImGui::PopID();
            }
            const bool full = static_cast<int>(s.preScreens.size()) >= BootScreenSettings::kMaxPreScreens;
            ImGui::BeginDisabled(full);
            if (ImGui::Button("+ エンブレム前に演出を追加")) {
                BootPreScreen screen;
                screen.name = s.preScreens.empty() ? "Notice" : "Screen " + std::to_string(s.preScreens.size() + 1);
                screen.texts.push_back(BootPreScreenText{});
                s.preScreens.push_back(screen);
                BootPreScreenWindow::GetInstance()->Open(static_cast<int>(s.preScreens.size()) - 1);
                changed = true;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("編集ウィンドウを開く")) BootPreScreenWindow::GetInstance()->Open();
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
