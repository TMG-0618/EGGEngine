#include "Renderer.h"
#include <cassert>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"

#ifdef EGG_EDITOR
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/ImGuiManager/ImGuiManager.h"
#endif

using namespace EGGEngine;

Renderer::~Renderer()
{
    OutputDebugStringA("Renderer Destroy\n");
}

Renderer* Renderer::GetInstance()
{
    static Renderer instance;
    return &instance;
}

void Renderer::Initialize(uint32_t width, uint32_t height
#ifdef EGG_EDITOR
    ,Editor* editor,
    ImGuiManager* imgui
#endif
)
{
    sceneTexture_.Initialize(width, height);

    fullscreenQuad_.Initialize();

    compositePipeline_.Create(
        L"EngineResources/Shaders/FullscreenQuad.VS.hlsl",
        L"EngineResources/Shaders/FullscreenQuad.PS.hlsl");
#ifdef EGG_EDITOR
	imgui_ = imgui;
	editor_ = editor;
#endif
    assert(sceneTexture_.GetResource());
}

void Renderer::Finalize()
{
    fullscreenQuad_.Finalize();

	compositePipeline_.Finalize();

    sceneTexture_.Finalize();

}

void Renderer::BeginFrame()
{
    auto* dx = DirectXCommon::GetInstance();

    dx->PreDraw();

    sceneTexture_.BeginRender();
}

void Renderer::EndFrame()
{
    sceneTexture_.EndRender();
}

void Renderer::Composite()
{
//#ifndef _DEBUG
    DrawSceneTexture();
//#endif
}

void Renderer::DrawSceneTexture()
{
    auto* dx = DirectXCommon::GetInstance();
    auto cmd = dx->GetCommandList();

    //
    // バックバッファ描画用PSO
    //
    cmd->SetGraphicsRootSignature(
        compositePipeline_.GetRootSignature());

    cmd->SetPipelineState(
        compositePipeline_.GetPipelineState());

    //
    // Viewport
    //
    D3D12_VIEWPORT vp{};
    vp.Width = (float)dx->GetBackBufferWidth();
    vp.Height = (float)dx->GetBackBufferHeight();
    vp.MaxDepth = 1.0f;

    cmd->RSSetViewports(1, &vp);

    D3D12_RECT scissor{};
    scissor.right = dx->GetBackBufferWidth();
    scissor.bottom = dx->GetBackBufferHeight();

    cmd->RSSetScissorRects(1, &scissor);

    //
    // SRVヒープ
    //
    ID3D12DescriptorHeap* heaps[]
    {
        dx->GetSRVHeap()
    };

    cmd->SetDescriptorHeaps(1, heaps);

    //
    // Quad描画
    //
    fullscreenQuad_.Draw(
        sceneTexture_.GetSRVHandle());
}

void Renderer::Present()
{
    DirectXCommon::GetInstance()->PostDraw();
}