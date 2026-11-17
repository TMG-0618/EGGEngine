#include "EGGEngine/Renderer/Weather/RainRenderer.h"

#include <cstring>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"

namespace EGGEngine {

    RainRenderer& RainRenderer::Get() {
        static RainRenderer instance;
        return instance;
    }

    bool RainRenderer::Create() {
        auto* dx = DirectXCommon::GetInstance();
        RootSignatureBuilder builder;
        builder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL);     // 0 : b0 雨の定数 (VS・PS)
        rootSignature_ = builder.Build(dx->GetDevice().Get(), "RainRootSignature");
        if (!rootSignature_) return false;

        auto vs = dx->CompileShader(L"EngineResources/Shaders/Rain.VS.hlsl", L"vs_6_0");
        auto ps = dx->CompileShader(L"EngineResources/Shaders/Rain.PS.hlsl", L"ps_6_0");
        if (!vs || !ps) return false;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = rootSignature_.Get();
        desc.InputLayout = { nullptr, 0 };      // 頂点バッファなし (SV_VertexID / SV_InstanceID だけ)
        desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.SampleDesc.Count = 1;
        desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.NumRenderTargets = 1;
        // 奥行きは見るが書かない (物の後ろの雨粒は隠れる。雨粒同士は隠し合わない)
        desc.DepthStencilState.DepthEnable = TRUE;
        desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        // アルファブレンド (画面のアルファは変えない)
        D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = TRUE;
        blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
        blend.DestBlendAlpha = D3D12_BLEND_ONE;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;   // シーンの画面 (DirectXCommon::rtvFormat_ と同じ)
        if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_)))) return false;
        desc.RTVFormats[0] = PostProcess::kHDRFormat;            // ポストプロセスの HDR
        if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&hdrPipeline_)))) return false;

        constants_ = dx->CreateBufferResource(static_cast<size_t>(kSlotSize) * kSlots);
        if (!constants_) return false;
        constants_->SetName(L"RainConstants");
        constants_->Map(0, nullptr, reinterpret_cast<void**>(&mapped_));
        return mapped_ != nullptr;
    }

    void RainRenderer::Render(const Camera& camera, RainConstants constants) {
        if (failed_ || constants.dropCount == 0 || constants.color.w <= 0.0f) return;
        if (!pipeline_ && !Create()) {
            failed_ = true;     // シェーダーが無い・作れない : 毎フレーム作り直さない
            return;
        }
        constants.viewProjection = camera.GetViewProjectionMatrix();
        constants.cameraPosition = camera.GetWorldPosition();
        // 定数の置き場所は順番に使い回す (PostDraw が毎フレーム GPU を待つので、前のフレームの分は使い終わっている。
        //   同じフレームの中では kSlots 個までなら重ならない)
        const uint32_t offset = slot_ * kSlotSize;
        std::memcpy(mapped_ + offset, &constants, sizeof(RainConstants));
        slot_ = (slot_ + 1) % kSlots;

        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->SetGraphicsRootSignature(rootSignature_.Get());
        cmd->SetPipelineState(PostProcess::IsHDRPass() ? hdrPipeline_.Get() : pipeline_.Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRootConstantBufferView(0, constants_->GetGPUVirtualAddress() + offset);
        cmd->DrawInstanced(6, constants.dropCount, 0, 0);
    }

    void RainRenderer::Finalize() {
        if (constants_ && mapped_) constants_->Unmap(0, nullptr);
        mapped_ = nullptr;
        constants_.Reset();
        pipeline_.Reset();
        hdrPipeline_.Reset();
        rootSignature_.Reset();
        slot_ = 0;
        failed_ = false;
    }

} // namespace EGGEngine
