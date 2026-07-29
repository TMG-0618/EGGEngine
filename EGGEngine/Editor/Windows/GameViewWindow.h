#pragma once

#include "EGGEngine/Editor/EditorWindow.h"
#include "externals/imgui/imgui.h"

namespace EGGEngine
{

    class GameViewWindow : public EditorWindow
    {
    public:

        void SetTexture(ImTextureID textureID);

        void Draw() override;

        bool IsHovered() const { return isHovered_; }
        bool IsFocused() const { return isFocused_; }

    private:

        ImTextureID textureID_{};

        bool isHovered_ = false;
        bool isFocused_ = false;

    };

}