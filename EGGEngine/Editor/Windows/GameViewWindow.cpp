#include "GameViewWindow.h"

#ifdef USE_IMGUI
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
        ImGui::Begin("Game View");

        isHovered_ = ImGui::IsWindowHovered();
        isFocused_ = ImGui::IsWindowFocused();

        if (textureID_ != 0)
        {
            constexpr float kAspect = 1280.0f / 720.0f;

            ImVec2 avail = ImGui::GetContentRegionAvail();

            // avail いっぱいに収まる、アスペクト比固定のサイズを計算
            ImVec2 imageSize;
            if (avail.x / avail.y > kAspect)
            {
                // ウィンドウが横長すぎる → 高さいっぱいに合わせて幅を決める
                imageSize.y = avail.y;
                imageSize.x = avail.y * kAspect;
            } else
            {
                // ウィンドウが縦長すぎる → 幅いっぱいに合わせて高さを決める
                imageSize.x = avail.x;
                imageSize.y = avail.x / kAspect;
            }

            // 余白を計算し、中央に配置する
            ImVec2 offset(
                (avail.x - imageSize.x) * 0.5f,
                (avail.y - imageSize.y) * 0.5f);

            ImVec2 cursorPos = ImGui::GetCursorPos();
            ImGui::SetCursorPos(ImVec2(cursorPos.x + offset.x, cursorPos.y + offset.y));

            ImGui::Image(textureID_, imageSize);
        }

        ImGui::End();
    }
}
#endif