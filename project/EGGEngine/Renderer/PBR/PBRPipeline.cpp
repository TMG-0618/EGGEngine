#include "EGGEngine/Renderer/PBR/PBRPipeline.h"

#include <cassert>
#include <wrl.h>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/Shadow/ShadowMap.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"

namespace EGGEngine::PBRPipeline {

    namespace {
        Microsoft::WRL::ComPtr<ID3D12RootSignature> gRootSignature;
        Microsoft::WRL::ComPtr<ID3D12RootSignature> gSkyboxRootSignature;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> gSkyboxPipelineStates[2];    // [0] = シーンの画面 (sRGB)、[1] = HDR

        D3D12_STATIC_SAMPLER_DESC MakeSampler(UINT shaderRegister, D3D12_TEXTURE_ADDRESS_MODE address) {
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = address;
            sampler.AddressV = address;
            sampler.AddressW = address;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            sampler.MaxLOD = D3D12_FLOAT32_MAX;
            sampler.ShaderRegister = shaderRegister;
            sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            return sampler;
        }
    } // namespace

    ID3D12RootSignature* GetRootSignature() {
        if (!gRootSignature) {
            auto* dx = DirectXCommon::GetInstance();
            RootSignatureBuilder builder;
            builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
                .AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)    // 0  PS b0 : マテリアル
                .AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX)   // 1  VS b0 : ワールド行列
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 2  PS t0 : 下地の色
                .AddCBV(1, D3D12_SHADER_VISIBILITY_PIXEL)    // 3  PS b1 : ライト
                .AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX)   // 4  VS b1 : ビュー × プロジェクション
                .AddCBV(2, D3D12_SHADER_VISIBILITY_PIXEL)    // 5  PS b2 : カメラ
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 6  PS t1 : ノーマル
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 7  PS t2 : メタリック / ラフネス
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 8  PS t3 : オクルージョン
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 9  PS t4 : 自己発光
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 10 PS t5 : 環境マップ (キューブ)
                .AddCBV(3, D3D12_SHADER_VISIBILITY_PIXEL)    // 11 PS b3 : 環境
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 6, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 12 PS t6 : シャドウマップ
                .AddCBV(4, D3D12_SHADER_VISIBILITY_PIXEL)    // 13 PS b4 : 影
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 7, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 14 PS t7 : スポットライトの影
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 8, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 15 PS t8 : ポイントライトの影
                .AddCBV(5, D3D12_SHADER_VISIBILITY_PIXEL)    // 16 PS b5 : ポイント / スポットの影
                .AddCBV(6, D3D12_SHADER_VISIBILITY_PIXEL)    // 17 PS b6 : マテリアルグラフの値 (グラフのシェーダーだけ)
                .AddStaticSampler(MakeSampler(0, D3D12_TEXTURE_ADDRESS_MODE_WRAP))
                .AddStaticSampler(MakeSampler(1, D3D12_TEXTURE_ADDRESS_MODE_CLAMP))
                .AddStaticSampler(ShadowMap::MakeComparisonSampler(2));
            gRootSignature = builder.Build(dx->GetDevice().Get(), "PBRRootSignature");
        }
        return gRootSignature.Get();
    }

    ID3D12RootSignature* GetSkyboxRootSignature() {
        if (!gSkyboxRootSignature) {
            auto* dx = DirectXCommon::GetInstance();
            RootSignatureBuilder builder;
            builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE)
                .AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)    // 0 PS b0 : スカイボックス (画面 → ワールド)
                .AddCBV(1, D3D12_SHADER_VISIBILITY_PIXEL)    // 1 PS b1 : 環境
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 2 PS t0 : 環境マップ
                .AddStaticSampler(MakeSampler(0, D3D12_TEXTURE_ADDRESS_MODE_CLAMP));
            gSkyboxRootSignature = builder.Build(dx->GetDevice().Get(), "SkyboxRootSignature");
        }
        return gSkyboxRootSignature.Get();
    }

    ID3D12PipelineState* GetSkyboxPipelineState(bool hdr) {
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& gSkyboxPipelineState = gSkyboxPipelineStates[hdr ? 1 : 0];
        if (!gSkyboxPipelineState) {
            auto* dx = DirectXCommon::GetInstance();
            auto vs = dx->CompileShader(L"EngineResources/Shaders/Skybox.VS.hlsl", L"vs_6_0");
            auto ps = dx->CompileShader(L"EngineResources/Shaders/Skybox.PS.hlsl", L"ps_6_0");
            assert(vs && ps);

            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = GetSkyboxRootSignature();
            desc.InputLayout = { nullptr, 0 };     // 頂点バッファなし (SV_VertexID で三角形を作る)
            desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
            desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
            desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.RasterizerState.DepthClipEnable = FALSE;  // 一番奥 (1.0) ちょうどに描くので、切り取らない
            // 一番奥 (1.0) に描く。奥行きは書かない (既に何かが描かれた所には出ない)
            desc.DepthStencilState.DepthEnable = TRUE;
            desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
            desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
            desc.NumRenderTargets = 1;
            desc.RTVFormats[0] = hdr ? PostProcess::kHDRFormat : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;      // sRGB は DirectXCommon::rtvFormat_ / RenderTexture と同じ
            desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.SampleDesc.Count = 1;
            desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
            const HRESULT hr = dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&gSkyboxPipelineState));
            assert(SUCCEEDED(hr));
            (void)hr;
        }
        return gSkyboxPipelineState.Get();
    }

    void Finalize() {
        for (auto& pso : gSkyboxPipelineStates) pso.Reset();
        gSkyboxRootSignature.Reset();
        gRootSignature.Reset();
    }

} // namespace EGGEngine::PBRPipeline
