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

    private:

        ImTextureID textureID_{};

    };

}