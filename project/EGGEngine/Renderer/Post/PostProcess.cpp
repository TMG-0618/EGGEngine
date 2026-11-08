#include "EGGEngine/Renderer/Post/PostProcess.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/PBR/PBRTypes.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/SceneData/SceneData.h"

namespace EGGEngine {

    bool PostProcess::hdrPass_ = false;

    namespace {
        D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = resource;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = before;
            barrier.Transition.StateAfter = after;
            return barrier;
        }

        int TonemapIndex(const std::string& name) {
            if (name == "ACES") return 1;
            if (name == "Neutral") return 2;
            if (name == "Reinhard") return 3;
            return 0;
        }
    } // namespace

    PostProcess& PostProcess::Get() {
        static PostProcess instance;
        return instance;
    }

    // ============================================================
    // 描画先 (HDR の画面・ブルームの段)
    // ============================================================
    void PostProcess::CreateTarget(Target& target, uint32_t width, uint32_t height, UINT rtvIndex, const wchar_t* name) {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();

        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = kHDRFormat;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = kHDRFormat;      // 色 (0, 0, 0, 0) = 何も描いていない
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear, IID_PPV_ARGS(&target.resource));
        assert(SUCCEEDED(hr));
        (void)hr;
        target.resource->SetName(name);
        target.width = width;
        target.height = height;
        target.isRenderTarget = false;

        target.rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
        target.rtv.ptr += static_cast<SIZE_T>(rtvIndex) * rtvDescriptorSize_;
        D3D12_RENDER_TARGET_VIEW_DESC rtv{};
        rtv.Format = kHDRFormat;
        rtv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(target.resource.Get(), &rtv, target.rtv);

        const SRVAllocation srv = dx->GetSRVManager().Allocate();
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = kHDRFormat;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(target.resource.Get(), &view, srv.cpuHandle);
        target.srv = srv.gpuHandle;
        target.srvIndex = srv.index;
    }

    void PostProcess::ReleaseTarget(Target& target) {
        if (target.srvIndex != UINT32_MAX) DirectXCommon::GetInstance()->GetSRVManager().Free(target.srvIndex);
        target = Target{};
    }

    void PostProcess::EnsureTargets(uint32_t width, uint32_t height) {
        if (hdr_.resource && hdr_.width == width && hdr_.height == height) return;
        // 大きさが変わった (ウィンドウの大きさを変えた) : 作り直す。古いものは GPU が使い終わってから消す
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        if (hdr_.resource) graves_.push_back({ frame, hdr_ });
        hdr_ = Target{};
        for (int i = 0; i < kMaxBloomLevels; ++i) {
            if (bloom_[i].resource) graves_.push_back({ frame, bloom_[i] });
            bloom_[i] = Target{};
        }
        CreateTarget(hdr_, width, height, 0, L"PostProcessHDR");
        // ブルーム : 半分ずつ小さく (短い辺が 16 を切るまで、最大 kMaxBloomLevels 段)
        bloomLevels_ = 0;
        uint32_t w = (std::max)(width / 2, 1u), h = (std::max)(height / 2, 1u);
        while (bloomLevels_ < kMaxBloomLevels && (bloomLevels_ == 0 || (w >= 16 && h >= 16))) {
            CreateTarget(bloom_[bloomLevels_], w, h, static_cast<UINT>(1 + bloomLevels_), L"PostProcessBloom");
            ++bloomLevels_;
            w = (std::max)(w / 2, 1u);
            h = (std::max)(h / 2, 1u);
        }
    }

    void PostProcess::ToRenderTarget(Target& target) {
        if (target.isRenderTarget) return;
        const D3D12_RESOURCE_BARRIER barrier = Transition(target.resource.Get(),
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        DirectXCommon::GetInstance()->GetCommandList()->ResourceBarrier(1, &barrier);
        target.isRenderTarget = true;
    }

    void PostProcess::ToShaderResource(Target& target) {
        if (!target.isRenderTarget) return;
        const D3D12_RESOURCE_BARRIER barrier = Transition(target.resource.Get(),
            D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        DirectXCommon::GetInstance()->GetCommandList()->ResourceBarrier(1, &barrier);
        target.isRenderTarget = false;
    }

    D3D12_GPU_VIRTUAL_ADDRESS PostProcess::PushConstants(float texelWidth, float texelHeight) {
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        if (frame != constantFrame_) { constantFrame_ = frame; constantCursor_ = 0; }
        const int slot = (std::min)(constantCursor_++, kConstantSlots - 1);
        Constants c = base_;
        c.texelSize[0] = texelWidth;
        c.texelSize[1] = texelHeight;
        std::memcpy(constantsMapped_ + static_cast<size_t>(slot) * kConstantStride, &c, sizeof(c));
        return constantsResource_->GetGPUVirtualAddress() + static_cast<UINT64>(slot) * kConstantStride;
    }

    // ============================================================
    // 3D の物を HDR に描く
    // ============================================================
    void PostProcess::BeginScene(const ScenePostProcessData& settings, const SceneEnvironmentData& environment) {
        if (active_) return;
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();
        const uint64_t frame = dx->GetFrameCount();
        RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();

        for (auto it = graves_.begin(); it != graves_.end();) {
            if (frame >= it->frame + 3) { ReleaseTarget(it->target); it = graves_.erase(it); }
            else ++it;
        }
        if (!rtvHeap_) {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            heapDesc.NumDescriptors = 1 + kMaxBloomLevels;
            HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap_));
            assert(SUCCEEDED(hr));
            (void)hr;
            rtvDescriptorSize_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        }
        if (!constantsResource_) {
            constantsResource_ = dx->CreateBufferResource(kConstantStride * kConstantSlots);
            constantsResource_->SetName(L"PostProcessConstants");
            constantsResource_->Map(0, nullptr, reinterpret_cast<void**>(&constantsMapped_));
        }
        EnsureTargets(scene.GetWidth(), scene.GetHeight());

        // ---- このフレームの設定 ----
        Constants& c = base_;
        c.exposure = std::exp2(environment.exposure);
        c.tonemap = TonemapIndex(environment.tonemap);
        c.bloomEnabled = settings.bloom && bloomLevels_ > 0 && settings.bloomIntensity > 0.0f ? 1 : 0;
        c.bloomThreshold = (std::max)(settings.bloomThreshold, 0.0f);
        c.bloomKnee = (std::max)(settings.bloomThreshold * settings.bloomSoftKnee, 1e-4f);
        c.bloomIntensity = (std::max)(settings.bloomIntensity, 0.0f);
        c.bloomScatter = (std::clamp)(settings.bloomScatter, 0.0f, 1.0f);
        c.bloomTint[0] = PBR::SrgbToLinear(settings.bloomTint.x);
        c.bloomTint[1] = PBR::SrgbToLinear(settings.bloomTint.y);
        c.bloomTint[2] = PBR::SrgbToLinear(settings.bloomTint.z);
        // 色温度 (暖かい = 赤 + / 青 -) と色かぶり (マゼンタ = 緑 -)。明るさは変えない
        float wb[3] = { 1.0f + 0.2f * settings.temperature, 1.0f - 0.15f * settings.tint, 1.0f - 0.2f * settings.temperature };
        const float wbLuminance = 0.2126f * wb[0] + 0.7152f * wb[1] + 0.0722f * wb[2];
        for (int i = 0; i < 3; ++i) c.whiteBalance[i] = wb[i] / (std::max)(wbLuminance, 0.01f);
        c.colorFilter[0] = PBR::SrgbToLinear(settings.colorFilter.x);
        c.colorFilter[1] = PBR::SrgbToLinear(settings.colorFilter.y);
        c.colorFilter[2] = PBR::SrgbToLinear(settings.colorFilter.z);
        c.lift[0] = settings.lift.x; c.lift[1] = settings.lift.y; c.lift[2] = settings.lift.z;
        c.gamma[0] = settings.gamma.x; c.gamma[1] = settings.gamma.y; c.gamma[2] = settings.gamma.z;
        c.gain[0] = settings.gain.x; c.gain[1] = settings.gain.y; c.gain[2] = settings.gain.z;
        c.contrast = (std::clamp)(settings.contrast, -1.0f, 1.0f);
        c.saturation = (std::clamp)(settings.saturation, -1.0f, 1.0f);
        c.vignetteIntensity = (std::clamp)(settings.vignetteIntensity, 0.0f, 1.0f);
        c.vignetteSmoothness = (std::clamp)(settings.vignetteSmoothness, 0.0f, 1.0f);
        c.grain = (std::clamp)(settings.grain, 0.0f, 1.0f);
        c.time = static_cast<float>(frame % 997) * 0.731f;
        c.aspect = static_cast<float>(scene.GetWidth()) / static_cast<float>((std::max)(scene.GetHeight(), 1u));

        // ---- 描画先を HDR に (奥行きはシーンのものをそのまま使う) ----
        auto cmd = dx->GetCommandList();
        ToRenderTarget(hdr_);
        static const float kClear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        cmd->ClearRenderTargetView(hdr_.rtv, kClear, 0, nullptr);
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dx->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &hdr_.rtv, FALSE, &dsv);
        D3D12_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(hdr_.width);
        viewport.Height = static_cast<float>(hdr_.height);
        viewport.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &viewport);
        D3D12_RECT scissor{};
        scissor.right = static_cast<LONG>(hdr_.width);
        scissor.bottom = static_cast<LONG>(hdr_.height);
        cmd->RSSetScissorRects(1, &scissor);
        hdrPass_ = true;
        active_ = true;
    }

    void PostProcess::EndScene() {
        if (!active_) return;
        hdrPass_ = false;
        active_ = false;
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();
        ToShaderResource(hdr_);

        // ---- ブルーム : しきい値で取り出して半分ずつ縮め、小さい段から順にぼかしながら足し戻す ----
        if (base_.bloomEnabled) {
            ToRenderTarget(bloom_[0]);
            DrawPass(Pass::Prefilter, bloom_[0].rtv, bloom_[0].width, bloom_[0].height,
                PushConstants(1.0f / hdr_.width, 1.0f / hdr_.height), hdr_.srv, hdr_.srv);
            ToShaderResource(bloom_[0]);
            for (int i = 1; i < bloomLevels_; ++i) {
                ToRenderTarget(bloom_[i]);
                DrawPass(Pass::Downsample, bloom_[i].rtv, bloom_[i].width, bloom_[i].height,
                    PushConstants(1.0f / bloom_[i - 1].width, 1.0f / bloom_[i - 1].height), bloom_[i - 1].srv, bloom_[i - 1].srv);
                ToShaderResource(bloom_[i]);
            }
            for (int i = bloomLevels_ - 2; i >= 0; --i) {
                ToRenderTarget(bloom_[i]);
                DrawPass(Pass::Upsample, bloom_[i].rtv, bloom_[i].width, bloom_[i].height,
                    PushConstants(1.0f / bloom_[i + 1].width, 1.0f / bloom_[i + 1].height), bloom_[i + 1].srv, bloom_[i + 1].srv);
                ToShaderResource(bloom_[i]);
            }
        }

        // ---- 仕上げ : シーンの画面に重ねる ----
        DrawPass(Pass::Resolve, scene.GetRTVHandle(), scene.GetWidth(), scene.GetHeight(),
            PushConstants(1.0f / hdr_.width, 1.0f / hdr_.height), hdr_.srv, base_.bloomEnabled ? bloom_[0].srv : hdr_.srv);

        // 描画先をシーンの画面 (奥行きあり) に戻す
        scene.BindAsRenderTarget();
        cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
        cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
    }

    void PostProcess::DrawPass(Pass pass, D3D12_CPU_DESCRIPTOR_HANDLE rtv, uint32_t width, uint32_t height,
        D3D12_GPU_VIRTUAL_ADDRESS constants, D3D12_GPU_DESCRIPTOR_HANDLE source, D3D12_GPU_DESCRIPTOR_HANDLE source2) {
        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(width);
        viewport.Height = static_cast<float>(height);
        viewport.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &viewport);
        D3D12_RECT scissor{};
        scissor.right = static_cast<LONG>(width);
        scissor.bottom = static_cast<LONG>(height);
        cmd->RSSetScissorRects(1, &scissor);
        cmd->SetGraphicsRootSignature(GetRootSignature());
        cmd->SetPipelineState(GetPipelineState(pass));
        cmd->SetGraphicsRootConstantBufferView(0, constants);
        cmd->SetGraphicsRootDescriptorTable(1, source);
        cmd->SetGraphicsRootDescriptorTable(2, source2);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);
    }

    // ============================================================
    // パイプライン
    // ============================================================
    ID3D12RootSignature* PostProcess::GetRootSignature() {
        if (!rootSignature_) {
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            sampler.MaxLOD = D3D12_FLOAT32_MAX;
            sampler.ShaderRegister = 0;
            sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            RootSignatureBuilder builder;
            builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE)
                .AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)    // 0 PS b0 : 設定
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 1 PS t0
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 2 PS t1
                .AddStaticSampler(sampler);
            rootSignature_ = builder.Build(DirectXCommon::GetInstance()->GetDevice().Get(), "PostProcessRootSignature");
        }
        return rootSignature_.Get();
    }

    ID3D12PipelineState* PostProcess::GetPipelineState(Pass pass) {
        auto& pso = pipelineStates_[static_cast<int>(pass)];
        if (pso) return pso.Get();
        auto* dx = DirectXCommon::GetInstance();
        static const wchar_t* kShaders[] = {
            L"EngineResources/Shaders/BloomPrefilter.PS.hlsl",
            L"EngineResources/Shaders/BloomDownsample.PS.hlsl",
            L"EngineResources/Shaders/BloomUpsample.PS.hlsl",
            L"EngineResources/Shaders/PostResolve.PS.hlsl",
        };
        auto vs = dx->CompileShader(L"EngineResources/Shaders/PostFullscreen.VS.hlsl", L"vs_6_0");
        auto ps = dx->CompileShader(kShaders[static_cast<int>(pass)], L"ps_6_0");

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = GetRootSignature();
        desc.InputLayout = { nullptr, 0 };
        desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.DepthStencilState.DepthEnable = FALSE;
        desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.NumRenderTargets = 1;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.SampleDesc.Count = 1;
        desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        auto& rt = desc.BlendState.RenderTarget[0];
        rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (pass == Pass::Resolve) {
            // シーンの画面 (sRGB) へ : 結果 = 足す色 + 元の画面 × 2 つ目の出力 (デュアルソースブレンド)
            desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
            rt.BlendEnable = TRUE;
            rt.SrcBlend = D3D12_BLEND_ONE;
            rt.DestBlend = D3D12_BLEND_SRC1_COLOR;
            rt.BlendOp = D3D12_BLEND_OP_ADD;
            rt.SrcBlendAlpha = D3D12_BLEND_ONE;
            rt.DestBlendAlpha = D3D12_BLEND_ONE;
            rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        } else {
            desc.RTVFormats[0] = kHDRFormat;
            if (pass == Pass::Upsample) {
                // 縮めたときの画像に、小さい段をぼかして足す
                rt.BlendEnable = TRUE;
                rt.SrcBlend = D3D12_BLEND_ONE;
                rt.DestBlend = D3D12_BLEND_ONE;
                rt.BlendOp = D3D12_BLEND_OP_ADD;
                rt.SrcBlendAlpha = D3D12_BLEND_ONE;
                rt.DestBlendAlpha = D3D12_BLEND_ZERO;
                rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
            }
        }
        const HRESULT hr = dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
        assert(SUCCEEDED(hr));
        (void)hr;
        return pso.Get();
    }

    // ============================================================
    // 終了
    // ============================================================
    void PostProcess::Finalize() {
        for (Grave& grave : graves_) ReleaseTarget(grave.target);
        graves_.clear();
        ReleaseTarget(hdr_);
        for (Target& target : bloom_) ReleaseTarget(target);
        bloomLevels_ = 0;
        if (constantsResource_) constantsResource_->Unmap(0, nullptr);
        constantsResource_.Reset();
        constantsMapped_ = nullptr;
        rtvHeap_.Reset();
        for (auto& pso : pipelineStates_) pso.Reset();
        rootSignature_.Reset();
        active_ = false;
        hdrPass_ = false;
    }

} // namespace EGGEngine
