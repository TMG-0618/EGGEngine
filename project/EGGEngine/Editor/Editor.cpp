#include "Editor.h"
#include "EditorWindow.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/CharacterEditorWindow.h"
#include "TileMapEditorWindow.h"
#include "EGGEngine/Camera/DebugCamera/DebugCamera.h"
#include"EGGEngine/ImGuiManager/ImGuiManager.h"
#include"EGGEngine/RenderTexture/RenderTexture.h"
#include"EGGEngine/TileMap/TileMap.h"
#include <externals/nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include"SceneEditor.h"
#include"EGGEngine/WindowApp/WindowApp.h"
#include "SceneSwitcher.h"
#include "ProjectSettingsWindow.h"
#include "PackageWindow.h"
#include "InputActionsWindow.h"
#include "PrimitiveWindow.h"
#include "EditorSettingsWindow.h"
#include "EditorPreferences.h"
#include"BehaviorTreeEditorWindow.h"
#include "MaterialGraphWindow.h"
#include "ScriptConsoleWindow.h"
#include "ObjectPaletteWindow.h"
#include "DebugTextWindow.h"
#include "ParticleEditorWindow.h"
#include "SceneTransitionEditorWindow.h"
#include "UnsavedChangesDialog.h"
#include "ExternalChangeDialog.h"
#include "EditorBackdrop.h"
#include "PerformanceWindow.h"
#include "CameraViewWindow.h"
#include "AnimationClipWindow.h"
#include "EditorTheme.h"
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace EGGEngine
{

    Editor::~Editor() = default;

    Editor* Editor::GetInstance() {
        static Editor instance;
        return &instance;
    }


    void Editor::Initialize(ImGuiManager* imgui, RenderTexture& renderTexture)
    {
        imgui_ = imgui;
        renderTexture_ = &renderTexture;

#ifdef EGG_EDITOR
        // × ボタン・Alt+F4 : 保存していない変更があれば、閉じる前に確認する (閉じてよいと決まったら RequestQuit で終わる)
        WindowApp::GetInstance()->SetCloseRequestCallback([]() {
            if (!UnsavedChangesDialog::HasUnsaved()) return true;
            UnsavedChangesDialog::GetInstance()->Request([]() { WindowApp::GetInstance()->RequestQuit(); });
            return false;
        });

        InputActionsWindow::EnsureDefaultFile();    // Input Actions のファイルが無ければ作る (Project ウィンドウに出るように)

        auto gameView = std::make_unique<GameViewWindow>();
        gameViewWindow_ = gameView.get();
        RegisterGameTexture();
        windows_.push_back(std::move(gameView)); // GameViewは全シーン共通なのでここでOK

        windows_.push_back(std::make_unique<HierarchyWindow>());
        windows_.push_back(std::make_unique<InspectorWindow>());
        windows_.push_back(std::make_unique<ProjectWindow>());
        windows_.push_back(std::make_unique<AnimationClipWindow>());     // Animation (クリップのドープシート・Animator のステート)
        windows_.push_back(std::make_unique<AnimationWindow>());         // Transform Animation (TransformAnimation のキー)
        windows_.push_back(std::make_unique<BehaviorTreeEditorWindow>());
        windows_.push_back(std::make_unique<CharacterEditorWindow>());   // 格ゲーキャラメーカー (箱の人形・IK・2D の当たり判定)
        windows_.push_back(std::make_unique<MaterialGraphWindow>());
        windows_.push_back(std::make_unique<MaterialGraphWindow>(MaterialGraph::Domain::PostEffect));   // Post Effect Graph
        windows_.push_back(std::make_unique<ScriptConsoleWindow>());
        windows_.push_back(std::make_unique<ObjectPaletteWindow>());
        windows_.push_back(std::make_unique<DebugTextWindow>());
        windows_.push_back(std::make_unique<ParticleEditorWindow>());
        windows_.push_back(std::make_unique<SceneTransitionEditorWindow>());
        // Camera View : 選んだカメラ (ゲームのカメラ / 自由カメラ / シーンのカメラ) でシーンを見る。Windows メニューから開く
        for (int i = 1; i <= 4; ++i) windows_.push_back(std::make_unique<CameraViewWindow>(i));

        WindowApp::GetInstance()->SetDropFilesCallback(
            [](const std::vector<std::filesystem::path>& f) {
                // パッケージ化のウィンドウの上に落とされたら、そちら (スクショ) で受け取る。それ以外はプロジェクトに取り込む
                const POINT p = WindowApp::GetInstance()->GetLastDropPoint();
                if (PackageWindow::GetInstance()->HandleDrop(f, static_cast<float>(p.x), static_cast<float>(p.y))) return;
                SceneEditor::GetInstance()->ImportFiles(f);
            });



#endif

        LoadWindowStatesFromFile();
    }

    void Editor::Finalize()
    {
#ifdef EGG_EDITOR
        SaveCurrentSceneWindowStates(); // 今開いているシーンの状態も保存対象に含める
        SaveWindowStatesToFile();
        PerformanceWindow::GetInstance()->Shutdown();   // 使用率を測っているスレッドを止める
#endif
        // ウィンドウが持っている GPU の資源を、デバイスより先に手放す (ウィンドウ自体は static の Editor と一緒に最後に消える)
        for (auto& window : windows_) window->Finalize();
    }

    void Editor::Update()
    {
        for (auto& window : windows_)
        {
            if (window->IsOpen())
            {
                window->Update();
            }
        }
    }

    void Editor::Draw()
    {
        for (const auto& window : windows_)
        {
            if (window->IsOpen())
            {
                window->Draw();
            }
        }
    }

    void Editor::DrawMenuBar()
    {
#ifdef EGG_EDITOR
        if (ImGui::BeginMainMenuBar())
        {
            // 一番左 : エンブレムと FPS (クリックで Performance ウィンドウ : CPU・GPU の使用率など)
            PerformanceWindow::GetInstance()->DrawMenuBarChip();

            // File : パッケージ化 (Release の exe とリソースを 1_Game フォルダに書き出す)
            PackageWindow::GetInstance()->DrawMenu();

            // Edit : 元に戻す / やり直す・コピー / 貼り付け (シーンの中身)
            if (ImGui::BeginMenu("Edit"))
            {
                SceneEditor* scene = SceneEditor::GetInstance();
                const bool selected = scene->HasScene() && scene->GetSelected() != 0;
                const bool editable = scene->HasScene() && !scene->IsPlaying();
                if (ImGui::MenuItem("元に戻す", "Ctrl+Z", false, scene->CanUndo())) scene->Undo();
                if (ImGui::MenuItem("やり直す", "Ctrl+Y", false, scene->CanRedo())) scene->Redo();
                ImGui::Separator();
                if (ImGui::MenuItem("コピー", "Ctrl+C", false, selected)) scene->CopySelected();
                if (ImGui::MenuItem("貼り付け", "Ctrl+V", false, scene->CanPaste())) scene->Paste();
                if (ImGui::MenuItem("複製", "Shift+D", false, selected && editable)) scene->DuplicateSelected();
                if (ImGui::MenuItem("削除", "X / Delete", false, selected && editable)) scene->DeleteSelected();
                ImGui::EndMenu();
            }

            SceneSwitcher::GetInstance()->DrawMenu();

            if (ImGui::BeginMenu("Windows"))
            {
                for (const auto& window : windows_)
                {
                    bool open = window->IsOpen();
                    if (ImGui::MenuItem(window->GetName(), nullptr, &open))
                    {
                        window->SetOpen(open);

                        if (hasCurrentScene_)
                            sceneWindowStates_[currentScene_][window->GetName()] = open;

                    }
                }
                ImGui::EndMenu();
            }

            // 当たり判定 (コライダー) の表示切り替え
            if (ImGui::BeginMenu("Gizmos"))
            {
                using Mode = SceneObjectManager::ColliderGizmoMode;
                const Mode mode = SceneObjectManager::GetColliderGizmoMode();
                ImGui::TextDisabled("Colliders");
                if (ImGui::MenuItem("Off", nullptr, mode == Mode::Off)) SceneObjectManager::SetColliderGizmoMode(Mode::Off);
                if (ImGui::MenuItem("Attack + Selected", nullptr, mode == Mode::AttackAndSelected)) SceneObjectManager::SetColliderGizmoMode(Mode::AttackAndSelected);
                if (ImGui::MenuItem("All", nullptr, mode == Mode::All)) SceneObjectManager::SetColliderGizmoMode(Mode::All);
                ImGui::Separator();
                float thickness = SceneObjectManager::GetColliderGizmoThickness();
                if (ImGui::SliderFloat("Line Width", &thickness, 1.0f, 10.0f, "%.1f px"))
                    SceneObjectManager::SetColliderGizmoThickness(thickness);
                ImGui::Separator();
                bool uiVisible = SceneObjectManager::IsUIVisible();
                if (ImGui::MenuItem("Show UI", "Ctrl+U", &uiVisible)) SceneObjectManager::SetUIVisible(uiVisible);
                ImGui::Separator();
                // 視錐台カリング (カメラに映らない物を描かない)。オフにすると全部描く (見比べる用)
                bool culling = SceneObjectManager::GetFrustumCulling();
                if (ImGui::MenuItem("Frustum Culling", nullptr, &culling)) SceneObjectManager::SetFrustumCulling(culling);
                const SceneObjectManager::CullingStats& cull = SceneObjectManager::GetCullingStats();
                ImGui::TextDisabled("  draw %d / culled %d", cull.drawn, cull.culled);
                ImGui::TextDisabled("  shadow %d / culled %d", cull.shadowDrawn, cull.shadowCulled);
                ImGui::EndMenu();
            }

            EditorSettingsWindow::GetInstance()->DrawMenu();
            ProjectSettingsWindow::GetInstance()->DrawMenu();
            InputActionsWindow::GetInstance()->DrawMenu();      // Project → Input Actions...
            ScriptEngine::GetInstance()->DrawMenu();

            // メニューバーの下の縁 : ロゴのクロームの縁のような銀色の線
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
                dl->PushClipRectFullScreen();
                EditorTheme::DrawRule(dl, pos.x, pos.x + size.x, pos.y + size.y - 1.0f);
                dl->PopClipRect();
            }

            ImGui::EndMainMenuBar();
        }

        SceneSwitcher::GetInstance()->DrawPopup();
        ProjectSettingsWindow::GetInstance()->Draw();
        InputActionsWindow::GetInstance()->Draw();
        PackageWindow::GetInstance()->Draw();
        EditorExportWindow::GetInstance()->Draw();
        PrimitiveWindow::GetInstance()->Draw();
        EditorSettingsWindow::GetInstance()->Draw();
        PerformanceWindow::GetInstance()->Draw();
        UnsavedChangesDialog::GetInstance()->Draw();
        ExternalChangeDialog::GetInstance()->Draw();
        EditorBackdrop::Draw();     // ウィンドウの後ろ (何も置いていない所) のロゴ
        SceneEditor::GetInstance()->UpdateEditHistory();   // 元に戻す / やり直すの記録・Ctrl+Z / Y / C / V
#endif
    }

    void Editor::SaveCurrentSceneWindowStates()
    {
        if (!hasCurrentScene_)
            return;

        auto& record = sceneWindowStates_[currentScene_];
        for (auto& window : windows_)
        {
            record[window->GetName()] = window->IsOpen();
        }
    }

    void Editor::ApplySceneWindowStates(SceneID scene)
    {
        auto it = sceneWindowStates_.find(scene);

        for (auto& window : windows_)
        {
            if (it != sceneWindowStates_.end())
            {
                auto wIt = it->second.find(window->GetName());
                if (wIt != it->second.end())
                {
                    window->SetOpen(wIt->second);
                    continue;
                }
            }

            // このシーンで一度も記録が無いウィンドウは、初期状態(閉じておく。Game Viewは開いたままでも良い)
            // データシーン(Project の「+」で作るシーン)はエディタで組み立てるのが前提なので、
            // 配置に使うウィンドウは最初から開いておく
            const std::string name = window->GetName();
            if (name == "Game View") continue;
            const bool usedForEditing = (name == "Hierarchy" || name == "Inspector" || name == "Project");
            window->SetOpen(scene == SceneID::Data && usedForEditing);
        }
    }

    void Editor::OnSceneChanged(SceneID newScene)
    {
        SaveCurrentSceneWindowStates(); // 今出ていくシーンの状態を保存
        currentScene_ = newScene;
        hasCurrentScene_ = true;
        ApplySceneWindowStates(newScene); // 新しいシーンの記録を復元
    }

    void Editor::OnRenderTextureResized()
    {
        RegisterGameTexture();
    }

    void Editor::RegisterGameTexture()
    {
#ifdef EGG_EDITOR
        gameTextureID_ =
            imgui_->RegisterTexture(
                renderTexture_->GetResource(),
                renderTexture_->GetSRVDesc());

        gameViewWindow_->SetTexture(gameTextureID_);
#endif
    }

    void Editor::ReleaseGameTexture()
    {
#ifdef EGG_EDITOR
        if (gameTextureID_ == 0)
            return;

        imgui_->UnregisterTexture(gameTextureID_);

        gameTextureID_ = 0;
#endif
    }

    void Editor::Begin()
    {
#ifdef EGG_EDITOR

        imgui_->NewFrame();

        DrawMenuBar();

        imgui_->BeginDockspace();

#endif
    }

    void Editor::End()
    {
#ifdef EGG_EDITOR

        Draw();

        imgui_->EndDockspace();

        imgui_->Render();
#endif
    }

#ifdef EGG_EDITOR
    bool Editor::IsGameViewActive() const
    {
        return gameViewWindow_ &&
            gameViewWindow_->IsMouseOverGameImage() &&
            gameViewWindow_->IsFocused();
    }

#endif
    void Editor::SaveWindowStatesToFile()
    {
        json root;
        json scenesJson = json::object();

        for (auto& [sceneId, windowMap] : sceneWindowStates_)
        {
            json sceneJson = json::object();
            for (auto& [windowName, isOpen] : windowMap)
            {
                sceneJson[windowName] = isOpen;
            }
            scenesJson[std::to_string(static_cast<int>(sceneId))] = sceneJson;
        }

        root["Scenes"] = scenesJson;

        fs::path path(EditorPreferences::Path(kSaveFileName));
        if (path.has_parent_path())
            fs::create_directories(path.parent_path());

        std::ofstream file(path);
        if (!file.is_open())
            return;

        file << root.dump(4);
    }

    void Editor::LoadWindowStatesFromFile()
    {
        EditorPreferences::MigrateFile(kLegacySaveFilePath, kSaveFileName);   // 前の場所から 1 回だけ引き継ぐ
        std::ifstream file(EditorPreferences::Path(kSaveFileName));
        if (!file.is_open())
            return; // ファイルが無ければ何もしない（初回起動時など）

        json root;
        file >> root;

        if (!root.contains("Scenes"))
            return;

        sceneWindowStates_.clear();

        for (auto& [sceneIdStr, sceneJson] : root["Scenes"].items())
        {
            SceneID sceneId = static_cast<SceneID>(std::stoi(sceneIdStr));

            std::unordered_map<std::string, bool> windowMap;
            for (auto& [windowName, isOpen] : sceneJson.items())
            {
                // 「Asset Browser」は「Project」に名前を変えた。前の名前で保存された開閉状態を引き継ぐ
                const std::string key = (windowName == "Asset Browser") ? std::string("Project") : windowName;
                windowMap[key] = isOpen.get<bool>();
            }

            sceneWindowStates_[sceneId] = windowMap;
        }
    }

#ifdef EGG_EDITOR

    void Editor::SetGameViewCamera(Camera* camera)
    {
        if (gameViewWindow_)
        {
            gameViewWindow_->SetCamera(camera);
        }
    }

    void Editor::SetCameraControlEnabled(bool enabled)
    {
        cameraControlEnabled_ = enabled;
    }

    bool Editor::IsCameraControlEnabled() const
    {
        // ギズモにマウスが乗っている/ドラッグ中はカメラ操作を止める
        return cameraControlEnabled_ && !SceneEditor::GetInstance()->IsGizmoActive();
    }

    void Editor::SetDebugCamera(DebugCamera* debugCamera)
    {
        debugCamera_ = debugCamera;

        for (auto& window : windows_)
        {
            auto* tileMapWindow =
                dynamic_cast<TileMapEditorWindow*>(window.get());

            if (tileMapWindow)
            {
                tileMapWindow->SetDebugCamera(debugCamera_);
            }
        }
    }

#endif

#ifdef EGG_EDITOR
    void Editor::AddWindow(std::unique_ptr<EditorWindow> window)
    {
        if (!window)
        {
            return;
        }

        // 同名ウィンドウの二重登録を防ぐ
        const std::string name = window->GetName();

        for (auto it = windows_.begin(); it != windows_.end(); ++it)
        {
            if (std::string((*it)->GetName()) == name)
            {
                windows_.erase(it);
                break;
            }
        }

        // --------------------------------------------------------
        // 現在のシーンで保存されている開閉状態を復元
        // --------------------------------------------------------

        if (hasCurrentScene_)
        {
            auto it = sceneWindowStates_.find(currentScene_);

            if (it != sceneWindowStates_.end())
            {
                auto wIt = it->second.find(name);

                if (wIt != it->second.end())
                {
                    window->SetOpen(wIt->second);
                }
            }
        }

        windows_.push_back(std::move(window));
    }

#endif
#ifdef EGG_EDITOR
    void Editor::RemoveWindow(const std::string& name)
    {
        windows_.erase(
            std::remove_if(
                windows_.begin(),
                windows_.end(),
                [&](const std::unique_ptr<EditorWindow>& window)
                {
                    return std::string(window->GetName()) == name;
                }),
            windows_.end());
    }

#endif
}