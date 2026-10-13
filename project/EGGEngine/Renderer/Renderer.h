#pragma once

#include "EGGEngine/RenderTexture/RenderTexture.h"
#include"EGGEngine/FullScreenQuad/FullScreenQuad.h"
#include"EGGEngine/GraphicsPipeline/GraphicsPipeline.h"
#include<wrl.h>

namespace EGGEngine
{

	class Editor;
	class ImGuiManager;

    class Renderer
    {
    public:
        static Renderer* GetInstance();

        void Initialize(uint32_t width, uint32_t height
#ifdef EGG_EDITOR
            , EGGEngine::Editor* editor
            , EGGEngine::ImGuiManager* imgui
#endif
        );
        void Finalize();

        void BeginFrame();
        void EndFrame();

        void Present();

        RenderTexture& GetSceneTexture() { return sceneTexture_; }

        void Composite();

        ~Renderer();
    private:

        void DrawSceneTexture();

    private:


        RenderTexture sceneTexture_;

        GraphicsPipeline compositePipeline_;

        FullscreenQuad fullscreenQuad_;
#ifdef EGG_EDITOR
        Editor* editor_ = nullptr;
        ImGuiManager* imgui_ = nullptr;
#endif
    };

}