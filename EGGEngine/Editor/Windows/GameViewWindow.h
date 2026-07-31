#pragma once

#ifdef _DEBUG
#include "EGGEngine/Editor/EditorWindow.h"
#include "externals/imgui/imgui.h"
namespace EGGEngine
{

    class GameViewWindow : public EditorWindow
    {
    public:

        void SetTexture(ImTextureID textureID);

        void Draw() override;

        const char* GetName() const override { return "Game View"; }

        bool IsHovered() const { return isHovered_; }
        bool IsFocused() const { return isFocused_; }

    private:

        ImTextureID textureID_{};

        bool isHovered_ = false;
        bool isFocused_ = false;

    };

}
#endif