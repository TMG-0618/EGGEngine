#include "GameViewWindow.h"

#include "externals/imgui/imgui.h"
#include"EGGEngine/RenderTexture/RenderTexture.h"

namespace EGGEngine
{

    void GameViewWindow::SetTexture(ImTextureID textureID)
    {
        textureID_ = textureID;
    }

    void GameViewWindow::Draw()
    {
#ifdef USE_IMGUI
        ImGui::Begin("Game View");

        isHovered_ = ImGui::IsWindowHovered();
        isFocused_ = ImGui::IsWindowFocused();

        if (textureID_ != 0)
        {
            ImVec2 size = ImGui::GetContentRegionAvail();

            ImGui::Image(textureID_, size);
        }

        ImGui::End();
#endif
    }
}