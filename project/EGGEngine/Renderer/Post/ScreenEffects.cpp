#include "EGGEngine/Renderer/Post/ScreenEffects.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/Post/PostEffectLibrary.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/Renderer/Shadow/ShadowMap.h"

namespace EGGEngine {

    namespace {
        constexpr UINT kNoRtv = 0xFFFFFFFFu;
    } // namespace

    ScreenEffects& ScreenEffects::Get() {
        static ScreenEffects instance;
        return instance;
    }

    // ============================================================
    // 画像
    // ============================================================
    void ScreenEffects::CreateTarget(Target& target, uint32_t width, uint32_t height, DXGI_FORMAT format, UINT rtvSlot, const wchar_t* name) {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.Flags = rtvSlot != kNoRtv ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET : D3D12_RESOURCE_FLAG_NONE;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = format;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            rtvSlot != kNoRtv ? &clear : nullptr, IID_PPV_ARGS(&target.resource));
        assert(SUCCEEDED(hr));
        (void)hr;
        target.resource->SetName(name);
        target.width = width;
        target.height = height;
        target.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

        if (rtvSlot != kNoRtv) {
            target.rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
            target.rtv.ptr += static_cast<SIZE_T>(rtvSlot) * rtvDescriptorSize_;
            D3D12_RENDER_TARGET_VIEW_DESC rtv{};
            rtv.Format = format;
            rtv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            device->CreateRenderTargetView(target.resource.Get(), &rtv, target.rtv);
        }

        const SRVAllocation srv = dx->GetSRVManager().Allocate();
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = format;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(target.resource.Get(), &view, srv.cpuHandle);
        target.srv = srv.gpuHandle;
        target.srvIndex = srv.index;
    }

    void ScreenEffects::ReleaseTarget(Target& target) {
        if (target.srvIndex != UINT32_MAX) DirectXCommon::GetInstance()->GetSRVManager().Free(target.srvIndex);
        target = Target{};
    }

    void ScreenEffects::EnsureCommon() {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();
        const uint64_t frame = dx->GetFrameCount();
        for (auto it = graves_.begin(); it != graves_.end();) {
            if (frame >= it->frame + 3) { ReleaseTarget(it->target); it = graves_.erase(it); }
            else ++it;
        }
        if (!rtvHeap_) {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            heapDesc.NumDescriptors = kRtvCount;
            HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap_));
            assert(SUCCEEDED(hr));
            (void)hr;
            rtvDescriptorSize_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        }
        if (!constantsResource_) {
            constantsResource_ = dx->CreateBufferResource(kConstantStride * kConstantSlots);
            constantsResource_->SetName(L"ScreenEffectsConstants");
            constantsResource_->Map(0, nullptr, reinterpret_cast<void**>(&constantsMapped_));
        }
    }

    void ScreenEffects::EnsureTargets(uint32_t width, uint32_t height) {
        if (copy_.resource && copy_.width == width && copy_.height == height) return;
        // 大きさが変わった : 作り直す。古いものは GPU が使い終わってから消す
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        for (Target* t : { &copy_, &raw_, &mask_ }) {
            if (t->resource) graves_.push_back({ frame, *t });
            *t = Target{};
        }
        CreateTarget(copy_, width, height, kColorFormat, kNoRtv, L"ScreenEffectsCopy");
#ifdef EGG_EDITOR
        CreateTarget(raw_, width, height, kColorFormat, kNoRtv, L"ScreenEffectsRaw");
#endif
        CreateTarget(mask_, width, height, kMaskFormat, kRtvMask, L"ScreenEffectsMask");
        rawFrame_ = UINT64_MAX;
    }

    void ScreenEffects::EnsureDepthView() {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Resource* depth = dx->GetDepthStencilResource();
        if (!depth || depth == depthResource_.Get()) return;
        // 深度バッファが作り直された (ウィンドウの大きさを変えた) : 同じ番号に SRV を作り直す
        //  (前の深度バッファは参照を持っているので、新しい物が同じアドレスになることはない)
        depthResource_ = depth;
        if (depthSrvIndex_ == UINT32_MAX) {
            const SRVAllocation srv = dx->GetSRVManager().Allocate();
            depthSrvIndex_ = srv.index;
            depthSrvCpu_ = srv.cpuHandle;
            depthSrv_ = srv.gpuHandle;
        }
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        dx->GetDevice()->CreateShaderResourceView(depth, &view, depthSrvCpu_);
    }

    void ScreenEffects::Transition(Target& target, D3D12_RESOURCE_STATES after) {
        if (target.state == after) return;
        TransitionResource(target.resource.Get(), target.state, after);
        target.state = after;
    }

    void ScreenEffects::TransitionResource(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = resource;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = before;
        barrier.Transition.StateAfter = after;
        DirectXCommon::GetInstance()->GetCommandList()->ResourceBarrier(1, &barrier);
    }

    D3D12_GPU_VIRTUAL_ADDRESS ScreenEffects::PushConstants(const Constants& constants) {
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        if (frame != constantFrame_) { constantFrame_ = frame; constantCursor_ = 0; }
        const int slot = (std::min)(constantCursor_++, kConstantSlots - 1);
        std::memcpy(constantsMapped_ + static_cast<size_t>(slot) * kConstantStride, &constants, sizeof(Constants));
        return constantsResource_->GetGPUVirtualAddress() + static_cast<UINT64>(slot) * kConstantStride;
    }

    void ScreenEffects::FillFrame(Constants& c, uint32_t width, uint32_t height, float intensity, const float params[4], bool mask) const {
        const float w = static_cast<float>((std::max)(width, 1u));
        const float h = static_cast<float>((std::max)(height, 1u));
        const float time = PostEffectLibrary::Get().GetTime();
        c.size[0] = 1.0f / w; c.size[1] = 1.0f / h; c.size[2] = w; c.size[3] = h;
        c.time[0] = time; c.time[1] = std::sin(time); c.time[2] = nearZ_; c.time[3] = farZ_;
        c.info[0] = intensity;
        c.info[1] = mask ? 1.0f : 0.0f;
        c.info[2] = w / h;
        c.info[3] = static_cast<float>(DirectXCommon::GetInstance()->GetFrameCount() % 4096);
        for (int i = 0; i < 4; ++i) c.params[i] = params[i];
    }

    // ============================================================
    // 描く
    // ============================================================
    void ScreenEffects::DrawPass(PostEffectAsset& asset, D3D12_CPU_DESCRIPTOR_HANDLE rtv, uint32_t width, uint32_t height,
        D3D12_GPU_VIRTUAL_ADDRESS constants, D3D12_GPU_DESCRIPTOR_HANDLE source) {
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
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
        ID3D12DescriptorHeap* heaps[] = { dx->GetSRVHeap() };
        cmd->SetDescriptorHeaps(1, heaps);
        cmd->SetGraphicsRootSignature(GetRootSignature());
        cmd->SetPipelineState(asset.GetPipeline());
        cmd->SetGraphicsRootConstantBufferView(0, constants);
        cmd->SetGraphicsRootDescriptorTable(1, source);
        // 使っていない所にも、何か有効な画像を入れておく (シェーダーが読まない所は何でもよい)
        cmd->SetGraphicsRootDescriptorTable(2, depthSrv_.ptr != 0 ? depthSrv_ : source);
        cmd->SetGraphicsRootDescriptorTable(3, mask_.resource ? mask_.srv : source);
        const auto& textures = asset.GetTextures();
        for (size_t i = 0; i < textures.size(); ++i) {
            cmd->SetGraphicsRootDescriptorTable(static_cast<UINT>(4 + i), textures[i].ptr != 0 ? textures[i] : source);
        }
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);
    }

    void ScreenEffects::Render(const std::vector<Request>& effects, const Camera& camera) {
        bool any = false;
        for (const Request& r : effects) if (r.asset && r.asset->IsReady()) { any = true; break; }
        if (!any) return;

        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();
        ID3D12Resource* sceneResource = scene.GetResource();
        EnsureCommon();
        EnsureTargets(scene.GetWidth(), scene.GetHeight());
        EnsureDepthView();
        nearZ_ = camera.nearZ;
        farZ_ = camera.farZ;
        const D3D12_GPU_VIRTUAL_ADDRESS viewProjection = camera.GetConstBuffer() ? camera.GetConstBuffer()->GetGPUVirtualAddress() : 0;
        ID3D12Resource* depth = depthResource_.Get();
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dx->GetDSVHandle();

        // 今の画面を copy_ (と、エディタではプレビュー用に raw_) に写す
        auto copyScene = [&](Target& to) {
            TransitionResource(sceneResource, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
            Transition(to, D3D12_RESOURCE_STATE_COPY_DEST);
            cmd->CopyResource(to.resource.Get(), sceneResource);
            TransitionResource(sceneResource, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            Transition(to, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        };
#ifdef EGG_EDITOR
        if (raw_.resource) {
            copyScene(raw_);
            rawFrame_ = dx->GetFrameCount();
        }
#endif

        for (const Request& request : effects) {
            PostEffectAsset* asset = request.asset;
            if (!asset || !asset->IsReady()) continue;
            const bool masked = static_cast<bool>(request.drawMask);

            // ---- マスク : 付けたオブジェクトの形 (シーンの奥行きと比べる。奥行きは書かない) ----
            if (masked) {
                Transition(mask_, D3D12_RESOURCE_STATE_RENDER_TARGET);
                static const float kClear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
                cmd->ClearRenderTargetView(mask_.rtv, kClear, 0, nullptr);
                cmd->OMSetRenderTargets(1, &mask_.rtv, FALSE, &dsv);
                D3D12_VIEWPORT viewport{};
                viewport.Width = static_cast<float>(mask_.width);
                viewport.Height = static_cast<float>(mask_.height);
                viewport.MaxDepth = 1.0f;
                cmd->RSSetViewports(1, &viewport);
                D3D12_RECT scissor{};
                scissor.right = static_cast<LONG>(mask_.width);
                scissor.bottom = static_cast<LONG>(mask_.height);
                cmd->RSSetScissorRects(1, &scissor);
                request.drawMask(viewProjection, GetMaskPipelineState());
                Transition(mask_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }

            // ---- 今の画面を写して、それを読みながら画面に書き戻す ----
            copyScene(copy_);
            const bool readDepth = asset->UsesDepth() && depth;
            if (readDepth) TransitionResource(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            Constants c;
            FillFrame(c, scene.GetWidth(), scene.GetHeight(), request.intensity, request.params, masked);
            asset->FillSlots(c.v);
            DrawPass(*asset, scene.GetRTVHandle(), scene.GetWidth(), scene.GetHeight(), PushConstants(c), copy_.srv);
            if (readDepth) TransitionResource(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        }

        // 描画先をシーンの画面 (奥行きあり) に戻す
        scene.BindAsRenderTarget();
        cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
        cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
    }

    void ScreenEffects::GetSourceSize(uint32_t& width, uint32_t& height) const {
        RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();
        width = scene.GetWidth();
        height = scene.GetHeight();
    }

    D3D12_GPU_DESCRIPTOR_HANDLE ScreenEffects::RenderPreview(PostEffectAsset* asset, float intensity, const float params[4], uint32_t width, uint32_t height) {
        if (!asset || !asset->IsReady() || width == 0 || height == 0) return {};
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        EnsureCommon();
        EnsureDepthView();
        RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();
        // このフレームにエフェクトを掛けていれば、その前の画面。掛けていなければ今の画面 (ImGui の間は読む状態)
        const D3D12_GPU_DESCRIPTOR_HANDLE source = (rawFrame_ == dx->GetFrameCount() && raw_.resource) ? raw_.srv : scene.GetSRVHandle();

        if (!preview_.resource || preview_.width != width || preview_.height != height) {
            if (preview_.resource) graves_.push_back({ dx->GetFrameCount(), preview_ });
            preview_ = Target{};
            CreateTarget(preview_, width, height, kColorFormat, kRtvPreview, L"ScreenEffectsPreview");
        }
        Transition(preview_, D3D12_RESOURCE_STATE_RENDER_TARGET);
        ID3D12Resource* depth = depthResource_.Get();
        const bool readDepth = asset->UsesDepth() && depth;
        if (readDepth) TransitionResource(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        Constants c;
        FillFrame(c, scene.GetWidth(), scene.GetHeight(), intensity, params, false);
        asset->FillSlots(c.v);
        DrawPass(*asset, preview_.rtv, width, height, PushConstants(c), source);
        if (readDepth) TransitionResource(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        Transition(preview_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // バックバッファに戻す (ImGui はバックバッファに描く)
        const UINT backBufferIndex = dx->GetSwapChain()->GetCurrentBackBufferIndex();
        D3D12_CPU_DESCRIPTOR_HANDLE backBuffer = dx->GetRTVHandle(backBufferIndex);
        D3D12_CPU_DESCRIPTOR_HANDLE backDepth = dx->GetDSVHandle();
        cmd->OMSetRenderTargets(1, &backBuffer, false, &backDepth);
        D3D12_VIEWPORT full{ 0.0f, 0.0f, static_cast<float>(dx->GetBackBufferWidth()), static_cast<float>(dx->GetBackBufferHeight()), 0.0f, 1.0f };
        D3D12_RECT fullScissor{ 0, 0, static_cast<LONG>(dx->GetBackBufferWidth()), static_cast<LONG>(dx->GetBackBufferHeight()) };
        cmd->RSSetViewports(1, &full);
        cmd->RSSetScissorRects(1, &fullScissor);
        return preview_.srv;
    }

    // ============================================================
    // パイプライン
    // ============================================================
    ID3D12RootSignature* ScreenEffects::GetRootSignature() {
        if (!rootSignature_) {
            auto makeSampler = [](UINT reg, D3D12_FILTER filter, D3D12_TEXTURE_ADDRESS_MODE address) {
                D3D12_STATIC_SAMPLER_DESC sampler{};
                sampler.Filter = filter;
                sampler.AddressU = address;
                sampler.AddressV = address;
                sampler.AddressW = address;
                sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
                sampler.MaxLOD = D3D12_FLOAT32_MAX;
                sampler.ShaderRegister = reg;
                sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
                return sampler;
            };
            RootSignatureBuilder builder;
            builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE)
                .AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)                                                   // 0 PS b0 : 値
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 1 PS t0 : 今の画面
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 2 PS t1 : 奥行き
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 3 PS t2 : マスク
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 4 PS t3 : 画像 0
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 5 PS t4 : 画像 1
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 6 PS t5 : 画像 2
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 6, 1, D3D12_SHADER_VISIBILITY_PIXEL)  // 7 PS t6 : 画像 3
                .AddStaticSampler(makeSampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP))
                .AddStaticSampler(makeSampler(1, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP))
                .AddStaticSampler(makeSampler(2, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP));
            rootSignature_ = builder.Build(DirectXCommon::GetInstance()->GetDevice().Get(), "ScreenEffectsRootSignature");
        }
        return rootSignature_.Get();
    }

    ID3D12PipelineState* ScreenEffects::GetMaskPipelineState() {
        if (!maskPipeline_) {
            auto* dx = DirectXCommon::GetInstance();
            D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
            inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
            inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
            inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
            // 頂点シェーダは普通のモデルと同じ (同じ奥行きになる)。ピクセルシェーダは 1 を書くだけ
            auto vs = dx->CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");
            auto ps = dx->CompileShader(L"EngineResources/Shaders/PostEffectMask.PS.hlsl", L"ps_6_0");

            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = ShadowMap::Get().GetCasterRootSignature();
            desc.InputLayout = { inputElements, _countof(inputElements) };
            desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
            desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.RasterizerState.DepthClipEnable = TRUE;
            desc.RasterizerState.DepthBias = -16;        // 同じ奥行きの面 (オブジェクト自身) で、奥行きの比べっこに負けないように少し手前へ
            // シーンの奥行きと比べる (手前の物に隠れた所は描かない)。奥行きは書かない
            desc.DepthStencilState.DepthEnable = TRUE;
            desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
            desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
            desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
            desc.NumRenderTargets = 1;
            desc.RTVFormats[0] = kMaskFormat;
            desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.SampleDesc.Count = 1;
            desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
            const HRESULT hr = dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&maskPipeline_));
            assert(SUCCEEDED(hr));
            (void)hr;
        }
        return maskPipeline_.Get();
    }

    // ============================================================
    // 終了
    // ============================================================
    void ScreenEffects::Finalize() {
        for (Grave& grave : graves_) ReleaseTarget(grave.target);
        graves_.clear();
        ReleaseTarget(copy_);
        ReleaseTarget(raw_);
        ReleaseTarget(mask_);
        ReleaseTarget(preview_);
        if (depthSrvIndex_ != UINT32_MAX) DirectXCommon::GetInstance()->GetSRVManager().Free(depthSrvIndex_);
        depthSrvIndex_ = UINT32_MAX;
        depthSrv_ = {};
        depthResource_.Reset();
        if (constantsResource_) constantsResource_->Unmap(0, nullptr);
        constantsResource_.Reset();
        constantsMapped_ = nullptr;
        rtvHeap_.Reset();
        maskPipeline_.Reset();
        rootSignature_.Reset();
        rawFrame_ = UINT64_MAX;
    }

} // namespace EGGEngine
