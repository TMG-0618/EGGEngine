#include "EGGEngine/Renderer/Post/CameraSilhouette.h"

#include <cassert>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"

namespace EGGEngine {

    CameraSilhouette& CameraSilhouette::Get() {
        static CameraSilhouette instance;
        return instance;
    }

    bool CameraSilhouette::Create() {
        auto* dx = DirectXCommon::GetInstance();
        RootSignatureBuilder builder;
        builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
            .AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX)     // 0 VS b0 : ワールド行列
            .AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX)     // 1 VS b1 : ビュー × プロジェクション (カメラの定数の先頭)
            .AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL);     // 2 PS b0 : シルエットの色
        rootSignature_ = builder.Build(dx->GetDevice().Get(), "CameraSilhouetteRootSignature");
        if (!rootSignature_) return false;

        D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
        inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
        inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
        inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
        auto vs = dx->CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");
        auto ps = dx->CompileShader(L"EngineResources/Shaders/CameraSilhouette.PS.hlsl", L"ps_6_0");
        if (!vs || !ps) return false;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = rootSignature_.Get();
        desc.InputLayout = { inputElements, _countof(inputElements) };
        desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.SampleDesc.Count = 1;
        desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;   // シーンの描画先 (DirectXCommon::rtvFormat_ と同じ)

        // ---- 1 回目 : 相手の見えている所に印 (色は書かない) ----
        desc.RasterizerState.DepthBias = -16;      // 相手自身の奥行きに負けないよう、少し手前へ
        desc.DepthStencilState.DepthEnable = TRUE;
        desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        desc.DepthStencilState.StencilEnable = TRUE;
        desc.DepthStencilState.StencilReadMask = 0xFF;
        desc.DepthStencilState.StencilWriteMask = 0xFF;
        D3D12_DEPTH_STENCILOP_DESC mark{};
        mark.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        mark.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        mark.StencilPassOp = D3D12_STENCIL_OP_REPLACE;
        mark.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        desc.DepthStencilState.FrontFace = mark;
        desc.DepthStencilState.BackFace = mark;
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask = 0;
        if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&markPipeline_)))) return false;

        // ---- 2 回目 : 隠れている所 (奥行きが奥) で、印の無い所 (0) を色で。描いた所は 1 にして、重なっても 1 回だけ描く ----
        //   (腕と体が重なった所などで色が濃くならず、1 枚の紙のような同じ色になる)
        desc.RasterizerState.DepthBias = 0;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
        desc.DepthStencilState.StencilWriteMask = 0xFF;
        D3D12_DEPTH_STENCILOP_DESC draw{};
        draw.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        draw.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        draw.StencilPassOp = D3D12_STENCIL_OP_INCR_SAT;
        draw.StencilFunc = D3D12_COMPARISON_FUNC_EQUAL;
        desc.DepthStencilState.FrontFace = draw;
        desc.DepthStencilState.BackFace = draw;
        D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = TRUE;
        blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
        blend.DestBlendAlpha = D3D12_BLEND_ONE;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&drawPipeline_)))) return false;

        colorBuffer_ = dx->CreateBufferResource(256);
        if (!colorBuffer_) return false;
        colorBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&colorMapped_));
        return colorMapped_ != nullptr;
    }

    void CameraSilhouette::Render(const Camera& camera, const Vector4& color, const DrawTarget& drawTarget) {
        if (failed_ || !drawTarget || !camera.GetConstBuffer()) return;
        if (!drawPipeline_ && !Create()) {
            failed_ = true;     // シェーダーが無い・作れない : 毎フレーム作り直さない
            return;
        }
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        *colorMapped_ = color;
        const D3D12_GPU_VIRTUAL_ADDRESS viewProjection = camera.GetConstBuffer()->GetGPUVirtualAddress();
        const D3D12_GPU_VIRTUAL_ADDRESS colorAddress = colorBuffer_->GetGPUVirtualAddress();
        // ステンシルだけを消す (奥行きはシーンの物をそのまま使う)
        cmd->ClearDepthStencilView(dx->GetDSVHandle(), D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
        cmd->OMSetStencilRef(1);
        drawTarget(markPipeline_.Get(), rootSignature_.Get(), viewProjection, colorAddress);
        cmd->OMSetStencilRef(0);    // 2 回目 : 印 (1) も、もう描いた所 (1) も描かない
        drawTarget(drawPipeline_.Get(), rootSignature_.Get(), viewProjection, colorAddress);
        cmd->OMSetStencilRef(0);
    }

    void CameraSilhouette::Finalize() {
        if (colorBuffer_ && colorMapped_) colorBuffer_->Unmap(0, nullptr);
        colorMapped_ = nullptr;
        colorBuffer_.Reset();
        markPipeline_.Reset();
        drawPipeline_.Reset();
        rootSignature_.Reset();
        failed_ = false;
    }

} // namespace EGGEngine
