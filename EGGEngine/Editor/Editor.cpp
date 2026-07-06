#include "Editor.h"

#include "EditorWindow.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"

namespace EGGEngine
{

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
}