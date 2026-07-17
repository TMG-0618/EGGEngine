#include "Editor.h"

#include "EditorWindow.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/CharacterEditorWindow.h"

namespace EGGEngine
{


    Editor::~Editor() = default;

    Editor* Editor::GetInstance() {
        static Editor instance;
        return &instance;
    }


    void Editor::Initialize(
        ImGuiManager& imgui,
        RenderTexture& renderTexture)
    {
        imgui_ = &imgui;
        renderTexture_ = &renderTexture;

        auto gameView = std::make_unique<GameViewWindow>();

        gameViewWindow_ = gameView.get();

        RegisterGameTexture();

        windows_.push_back(std::move(gameView));

        windows_.push_back(std::make_unique<CharacterEditorWindow>());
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

    void Editor::OnRenderTextureResized()
    {
        RegisterGameTexture();
    }

    void Editor::RegisterGameTexture()
    {
        gameTextureID_ =
            imgui_->RegisterTexture(
                renderTexture_->GetResource(),
                renderTexture_->GetSRVDesc());

        gameViewWindow_->SetTexture(gameTextureID_);
    }

    void Editor::ReleaseGameTexture()
    {
        if (gameTextureID_ == 0)
            return;

        imgui_->UnregisterTexture(gameTextureID_);

        gameTextureID_ = 0;
    }

    void Editor::Begin()
    {
#ifdef _DEBUG

        imgui_->NewFrame();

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

    bool Editor::IsGameViewActive() const {
        return gameViewWindow_ && gameViewWindow_->IsHovered() && gameViewWindow_->IsFocused();
    }
}