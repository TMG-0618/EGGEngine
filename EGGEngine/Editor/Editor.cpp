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

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace EGGEngine
{

    Editor::~Editor() = default;

    Editor* Editor::GetInstance() {
        static Editor instance;
        return &instance;
    }


    void Editor::Initialize(
        ImGuiManager* imgui,
        RenderTexture& renderTexture,
        TileMap* tileMap)
    {
        imgui_ = imgui;
        renderTexture_ = &renderTexture;
        tileMap_ = tileMap;

#ifdef _DEBUG

        auto gameView =
            std::make_unique<GameViewWindow>();

        gameViewWindow_ = gameView.get();

        RegisterGameTexture();

        windows_.push_back(std::move(gameView));

        windows_.push_back(
            std::make_unique<CharacterEditorWindow>());

        auto tileMapWindow =
            std::make_unique<TileMapEditorWindow>();

        tileMapWindow->SetTileMap(tileMap_);
        tileMapWindow->SetGameViewWindow(
            gameViewWindow_);

        windows_.push_back(
            std::move(tileMapWindow));

#endif

        // 保存されている状態を復元
        LoadWindowStatesFromFile();
    }

    void Editor::Finalize()
    {
#ifdef _DEBUG
        SaveCurrentSceneWindowStates(); // 今開いているシーンの状態も保存対象に含める
        SaveWindowStatesToFile();
#endif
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

        if (tileMap_ &&
            tileMap_->IsDirty())
        {
            tileMap_->Save(
                "resources/TileMap.json");

            tileMap_->ClearDirty();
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
#ifdef _DEBUG
        if (ImGui::BeginMainMenuBar())
        {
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
            ImGui::EndMainMenuBar();
        }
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
            if (std::string(window->GetName()) != "Game View")
                window->SetOpen(false);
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
#ifdef _DEBUG
        gameTextureID_ =
            imgui_->RegisterTexture(
                renderTexture_->GetResource(),
                renderTexture_->GetSRVDesc());

        gameViewWindow_->SetTexture(gameTextureID_);
#endif
    }

    void Editor::ReleaseGameTexture()
    {
#ifdef _DEBUG
        if (gameTextureID_ == 0)
            return;

        imgui_->UnregisterTexture(gameTextureID_);

        gameTextureID_ = 0;
#endif
    }

    void Editor::Begin()
    {
#ifdef _DEBUG

        imgui_->NewFrame();

        DrawMenuBar();

        imgui_->BeginDockspace();

#endif
    }

    void Editor::End()
    {
#ifdef _DEBUG

        Draw();

        imgui_->EndDockspace();

        imgui_->Render();
#endif
    }

#ifdef _DEBUG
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

        fs::path path(kSaveFilePath);
        if (path.has_parent_path())
            fs::create_directories(path.parent_path());

        std::ofstream file(path);
        if (!file.is_open())
            return;

        file << root.dump(4);
    }

    void Editor::LoadWindowStatesFromFile()
    {
        std::ifstream file(kSaveFilePath);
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
                windowMap[windowName] = isOpen.get<bool>();
            }

            sceneWindowStates_[sceneId] = windowMap;
        }
    }

#ifdef _DEBUG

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
        return cameraControlEnabled_;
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

}