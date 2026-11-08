#include "EGGEngine/UI/UINeonLine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine::UINeonLine {

    namespace {
        // シェーダーの cbuffer NeonLine と同じ並び
        struct Constants {
            float rect[4];
            float screen[4];
            float coreColor[4];
            float glowColor[4];
            float widths[4];
            float head[4];
            float lineX[4];
            float points[kMaxPoints * 2];
        };
        constexpr size_t kStride = (sizeof(Constants) + 255) & ~size_t(255);
        constexpr int kSlotsPerFrame = 64;      // 1 フレームに描ける線の数
        constexpr int kFrames = 3;              // GPU がまだ使っているかもしれないので、フレームごとにずらす

        struct State {
            bool tried = false;
            bool ready = false;
            Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature;
            Microsoft::WRL::ComPtr<ID3D12PipelineState> additivePSO;
            Microsoft::WRL::ComPtr<ID3D12PipelineState> alphaPSO;
            Microsoft::WRL::ComPtr<ID3D12Resource> constants;
            uint8_t* mapped = nullptr;
            uint64_t frame = ~0ull;
            int slot = 0;
        };
        State& Get() { static State s; return s; }

        float ToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

        D3D12_BLEND_DESC MakeBlend(bool additive) {
            D3D12_BLEND_DESC blend{};
            D3D12_RENDER_TARGET_BLEND_DESC& rt = blend.RenderTarget[0];
            rt.BlendEnable = TRUE;
            rt.SrcBlend = additive ? D3D12_BLEND_ONE : D3D12_BLEND_SRC_ALPHA;
            rt.DestBlend = additive ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;
            rt.BlendOp = D3D12_BLEND_OP_ADD;
            rt.SrcBlendAlpha = D3D12_BLEND_ZERO;    // 透明度は描く先のまま
            rt.DestBlendAlpha = D3D12_BLEND_ONE;
            rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
            rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            return blend;
        }

        bool Create(State& s) {
            auto* dx = DirectXCommon::GetInstance();
            ID3D12Device* device = dx->GetDevice().Get();
            RootSignatureBuilder builder;
            builder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL);     // 0 b0 : 線の情報
            s.rootSignature = builder.Build(device, "UINeonLineRootSignature");
            if (!s.rootSignature) return false;

            auto vs = dx->CompileShader(L"EngineResources/Shaders/UINeonLine.VS.hlsl", L"vs_6_0");
            auto ps = dx->CompileShader(L"EngineResources/Shaders/UINeonLine.PS.hlsl", L"ps_6_0");
            if (!vs || !ps) return false;

            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = s.rootSignature.Get();
            desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
            desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.RasterizerState.DepthClipEnable = TRUE;
            desc.DepthStencilState.DepthEnable = FALSE;         // UI は一番手前。奥行きは見ない
            desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
            desc.NumRenderTargets = 1;
            desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;   // UI のスプライトと同じ (Model の αブレンド版)
            desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.SampleDesc.Count = 1;
            desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
            desc.BlendState = MakeBlend(true);
            if (FAILED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&s.additivePSO)))) return false;
            desc.BlendState = MakeBlend(false);
            if (FAILED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&s.alphaPSO)))) return false;

            s.constants = dx->CreateBufferResource(kStride * kSlotsPerFrame * kFrames);
            s.constants->SetName(L"UINeonLineConstants");
            s.constants->Map(0, nullptr, reinterpret_cast<void**>(&s.mapped));
            return s.mapped != nullptr;
        }
    } // namespace

    void Draw(const DrawParams& params, float sx, float sy) {
        State& s = Get();
        if (!s.tried) { s.tried = true; s.ready = Create(s); }
        if (!s.ready || params.points.size() < 2 || params.size.x <= 0.0f || params.size.y <= 0.0f) return;

        auto* dx = DirectXCommon::GetInstance();
        const uint64_t frame = dx->GetFrameCount();
        if (frame != s.frame) { s.frame = frame; s.slot = 0; }
        if (s.slot >= kSlotsPerFrame) return;   // 1 フレームに描ける数を超えた
        const size_t index = static_cast<size_t>(frame % kFrames) * kSlotsPerFrame + static_cast<size_t>(s.slot++);

        // にじみが四角の外で切れないよう、にじみの広がりの 3 倍だけ外側まで描く
        const float scale = 0.5f * (sx + sy);
        const float margin = (std::max)(params.glowWidth * 3.0f, params.coreWidth * 2.0f) * scale + 2.0f;
        Constants c{};
        c.rect[0] = params.topLeft.x * sx - margin;
        c.rect[1] = params.topLeft.y * sy - margin;
        c.rect[2] = params.size.x * sx + margin * 2.0f;
        c.rect[3] = params.size.y * sy + margin * 2.0f;
        // 画面の大きさは、スプライトと同じく「基準解像度 × 倍率」(SceneObjectManager::DrawUI と同じ求め方)
        c.screen[0] = UIPlatform::kReferenceWidth * sx;
        c.screen[1] = UIPlatform::kReferenceHeight * sy;
        const size_t count = (std::min)(params.points.size(), static_cast<size_t>(kMaxPoints));
        c.screen[2] = static_cast<float>(count);
        for (int i = 0; i < 3; ++i) {
            c.coreColor[i] = ToLinear((&params.coreColor.x)[i]);
            c.glowColor[i] = ToLinear((&params.glowColor.x)[i]);
        }
        c.coreColor[3] = params.coreColor.w;
        c.glowColor[3] = params.glowColor.w;
        c.widths[0] = params.coreWidth * scale;
        c.widths[1] = params.glowWidth * scale;
        c.widths[2] = params.fadeLeft * sx;
        c.widths[3] = params.fadeRight * sx;
        for (size_t i = 0; i < count; ++i) {
            c.points[i * 2 + 0] = params.points[i].x * sx + margin;
            c.points[i * 2 + 1] = params.points[i].y * sy + margin;
        }
        c.head[0] = c.points[(count - 1) * 2];
        c.head[1] = params.headRadius * scale;
        c.head[2] = params.headBoost;
        c.head[3] = (std::clamp)(params.opacity, 0.0f, 1.0f);
        c.lineX[0] = c.points[0];
        c.lineX[1] = c.points[(count - 1) * 2];
        std::memcpy(s.mapped + index * kStride, &c, sizeof(c));

        auto cmd = dx->GetCommandList();
        cmd->SetGraphicsRootSignature(s.rootSignature.Get());
        cmd->SetPipelineState(params.additive ? s.additivePSO.Get() : s.alphaPSO.Get());
        cmd->SetGraphicsRootConstantBufferView(0, s.constants->GetGPUVirtualAddress() + index * kStride);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        cmd->DrawInstanced(4, 1, 0, 0);
    }

    void Finalize() {
        State& s = Get();
        if (s.constants && s.mapped) s.constants->Unmap(0, nullptr);
        s = State{};
    }

} // namespace EGGEngine::UINeonLine
