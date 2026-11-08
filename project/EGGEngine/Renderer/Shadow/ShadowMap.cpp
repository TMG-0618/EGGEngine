#include "EGGEngine/Renderer/Shadow/ShadowMap.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/SceneData/SceneData.h"

namespace EGGEngine {

    namespace {
        Vector3 Normalized(const Vector3& v, const Vector3& fallback) {
            const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return length > 1e-5f ? Vector3{ v.x / length, v.y / length, v.z / length } : fallback;
        }
        Vector3 Cross(const Vector3& a, const Vector3& b) {
            return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
        }
        float Dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

        // ビュー行列 (左手系、行ベクトル : LookAtLH と同じ)。forward = 見る向き、up = 上の目安
        Matrix4x4 LookAt(const Vector3& eye, const Vector3& forward, const Vector3& up) {
            const Vector3 z = Normalized(forward, { 0.0f, 0.0f, 1.0f });
            const Vector3 x = Normalized(Cross(up, z), { 1.0f, 0.0f, 0.0f });
            const Vector3 y = Cross(z, x);
            Matrix4x4 view = Matrix4x4::MakeIdentity();
            view.m[0][0] = x.x; view.m[0][1] = y.x; view.m[0][2] = z.x; view.m[0][3] = 0.0f;
            view.m[1][0] = x.y; view.m[1][1] = y.y; view.m[1][2] = z.y; view.m[1][3] = 0.0f;
            view.m[2][0] = x.z; view.m[2][1] = y.z; view.m[2][2] = z.z; view.m[2][3] = 0.0f;
            view.m[3][0] = -Dot(x, eye); view.m[3][1] = -Dot(y, eye); view.m[3][2] = -Dot(z, eye); view.m[3][3] = 1.0f;
            return view;
        }

        // 透視投影 (PerspectiveFovLH、縦横 1 : 1。奥行き near〜far → 0〜1)
        Matrix4x4 Perspective(float fovY, float nearZ, float farZ) {
            const float scale = 1.0f / std::tan(fovY * 0.5f);
            Matrix4x4 projection{};
            for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) projection.m[r][c] = 0.0f;
            projection.m[0][0] = scale;
            projection.m[1][1] = scale;
            projection.m[2][2] = farZ / (farZ - nearZ);
            projection.m[2][3] = 1.0f;
            projection.m[3][2] = -nearZ * farZ / (farZ - nearZ);
            return projection;
        }

        float LocalNear(float range) { return (std::max)(0.05f, range * 0.01f); }

        D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = resource;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = before;
            barrier.Transition.StateAfter = after;
            return barrier;
        }
    } // namespace

    ShadowMap& ShadowMap::Get() {
        static ShadowMap instance;
        return instance;
    }

    D3D12_STATIC_SAMPLER_DESC ShadowMap::MakeComparisonSampler(UINT shaderRegister) {
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;    // 周りの 2x2 と比べて補間 (ふちがなめらか)
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        sampler.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;          // 範囲の外 = 一番奥 = 光が届く
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderRegister = shaderRegister;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        return sampler;
    }

    // ============================================================
    // 資源
    // ============================================================
    void ShadowMap::CreateTexture(int size) {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();

        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = static_cast<UINT64>(size);
        desc.Height = static_cast<UINT>(size);
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS;     // 奥行きとして書き、R32_FLOAT として読む
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = DXGI_FORMAT_D32_FLOAT;
        clear.DepthStencil.Depth = 1.0f;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear, IID_PPV_ARGS(&texture_.resource));
        assert(SUCCEEDED(hr));
        (void)hr;
        texture_.resource->SetName(L"ShadowMap");
        texture_.size = size;
        texture_.inDepthWrite = false;

        D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
        dsv.Format = DXGI_FORMAT_D32_FLOAT;
        dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(texture_.resource.Get(), &dsv, DsvHandle(kDsvDirectional));

        const SRVAllocation srv = dx->GetSRVManager().Allocate();
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R32_FLOAT;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(texture_.resource.Get(), &view, srv.cpuHandle);
        texture_.srv = srv.gpuHandle;
        texture_.srvIndex = srv.index;
    }

    void ShadowMap::ReleaseTexture(Texture& texture) {
        if (texture.srvIndex != UINT32_MAX) DirectXCommon::GetInstance()->GetSRVManager().Free(texture.srvIndex);
        texture = Texture{};
    }

    void ShadowMap::CreateArrayTexture(Texture& texture, int size, int slices, bool cube, int dsvBase, const wchar_t* name) {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();

        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = static_cast<UINT64>(size);
        desc.Height = static_cast<UINT>(size);
        desc.DepthOrArraySize = static_cast<UINT16>(slices);
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = DXGI_FORMAT_D32_FLOAT;
        clear.DepthStencil.Depth = 1.0f;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear, IID_PPV_ARGS(&texture.resource));
        assert(SUCCEEDED(hr));
        (void)hr;
        texture.resource->SetName(name);
        texture.size = size;
        texture.inDepthWrite = false;

        // 1 枚ずつ描けるよう、枚数ぶんの DSV
        for (int i = 0; i < slices; ++i) {
            D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
            dsv.Format = DXGI_FORMAT_D32_FLOAT;
            dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
            dsv.Texture2DArray.FirstArraySlice = static_cast<UINT>(i);
            dsv.Texture2DArray.ArraySize = 1;
            device->CreateDepthStencilView(texture.resource.Get(), &dsv, DsvHandle(dsvBase + i));
        }

        const SRVAllocation srv = dx->GetSRVManager().Allocate();
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R32_FLOAT;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (cube) {
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
            view.TextureCubeArray.MipLevels = 1;
            view.TextureCubeArray.First2DArrayFace = 0;
            view.TextureCubeArray.NumCubes = static_cast<UINT>(slices / 6);
        } else {
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
            view.Texture2DArray.MipLevels = 1;
            view.Texture2DArray.ArraySize = static_cast<UINT>(slices);
        }
        device->CreateShaderResourceView(texture.resource.Get(), &view, srv.cpuHandle);
        texture.srv = srv.gpuHandle;
        texture.srvIndex = srv.index;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE ShadowMap::DsvHandle(int index) const {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += static_cast<SIZE_T>(index) * dsvDescriptorSize_;
        return handle;
    }

    void ShadowMap::ToDepthWrite(Texture& texture) {
        if (texture.inDepthWrite || !texture.resource) return;
        const D3D12_RESOURCE_BARRIER barrier = Transition(texture.resource.Get(),
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        DirectXCommon::GetInstance()->GetCommandList()->ResourceBarrier(1, &barrier);
        texture.inDepthWrite = true;
    }

    void ShadowMap::ToShaderResource(Texture& texture) {
        if (!texture.inDepthWrite || !texture.resource) return;
        const D3D12_RESOURCE_BARRIER barrier = Transition(texture.resource.Get(),
            D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        DirectXCommon::GetInstance()->GetCommandList()->ResourceBarrier(1, &barrier);
        texture.inDepthWrite = false;
    }

    void ShadowMap::BeginDepthPass(D3D12_CPU_DESCRIPTOR_HANDLE dsv, int size) {
        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        cmd->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
        D3D12_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(size);
        viewport.Height = static_cast<float>(size);
        viewport.MaxDepth = 1.0f;
        cmd->RSSetViewports(1, &viewport);
        D3D12_RECT scissor{};
        scissor.right = static_cast<LONG>(size);
        scissor.bottom = static_cast<LONG>(size);
        cmd->RSSetScissorRects(1, &scissor);
        cmd->SetGraphicsRootSignature(GetCasterRootSignature());
        cmd->SetPipelineState(GetCasterPipelineState());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    D3D12_GPU_VIRTUAL_ADDRESS ShadowMap::PushPassViewProjection(const Matrix4x4& viewProjection) {
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        if (frame != passFrame_) { passFrame_ = frame; passCursor_ = 0; }
        if (passCursor_ >= kPassSlots) return 0;    // 1 フレームの面の数の上限 (4 + 24 = 28 なので通常は足りる)
        const size_t offset = static_cast<size_t>(passCursor_++) * kSlotStride;
        std::memcpy(passMapped_ + offset, &viewProjection, sizeof(Matrix4x4));
        return passResource_->GetGPUVirtualAddress() + offset;
    }

    D3D12_GPU_VIRTUAL_ADDRESS ShadowMap::GetLocalConstantsAddress() const {
        return localConstantsResource_ ? localConstantsResource_->GetGPUVirtualAddress() : 0;
    }

    ShadowMap::Constants& ShadowMap::CurrentConstants() {
        return *reinterpret_cast<Constants*>(constantsMapped_ + static_cast<size_t>(slot_) * kSlotStride);
    }

    D3D12_GPU_VIRTUAL_ADDRESS ShadowMap::GetConstantsAddress() const {
        return constantsResource_ ? constantsResource_->GetGPUVirtualAddress() + static_cast<UINT64>(slot_) * kSlotStride : 0;
    }

    D3D12_GPU_VIRTUAL_ADDRESS ShadowMap::GetLightViewProjectionAddress() const {
        // 定数の先頭が lightViewProjection なので、Object3d.VS の ViewProjection (b1) としてそのまま使える
        return GetConstantsAddress();
    }

    // ============================================================
    // 更新
    // ============================================================
    void ShadowMap::Update(const SceneShadowData& settings, bool spotWanted, bool pointWanted) {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();
        const uint64_t frame = dx->GetFrameCount();

        if (!dsvHeap_) {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            heapDesc.NumDescriptors = kDsvCount;
            HRESULT hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap_));
            assert(SUCCEEDED(hr));
            (void)hr;
            dsvDescriptorSize_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        }
        if (!localConstantsResource_) {
            localConstantsResource_ = dx->CreateBufferResource(512);
            localConstantsResource_->SetName(L"LocalShadowConstants");
            localConstantsResource_->Map(0, nullptr, reinterpret_cast<void**>(&localConstants_));
            passResource_ = dx->CreateBufferResource(kSlotStride * kPassSlots);
            passResource_->SetName(L"ShadowPassViewProjection");
            passResource_->Map(0, nullptr, reinterpret_cast<void**>(&passMapped_));
        }
        if (!constantsResource_) {
            constantsResource_ = dx->CreateBufferResource(kSlotStride * kSlotCount);
            constantsResource_->SetName(L"ShadowConstants");
            constantsResource_->Map(0, nullptr, reinterpret_cast<void**>(&constantsMapped_));
            for (int i = 0; i < kSlotCount; ++i) {
                *reinterpret_cast<Constants*>(constantsMapped_ + static_cast<size_t>(i) * kSlotStride) = Constants{};
            }
        }

        // 作り直した古いシャドウマップ : GPU が使い終わってから消す
        for (auto it = graves_.begin(); it != graves_.end();) {
            if (frame >= it->frame + 3) { ReleaseTexture(it->texture); it = graves_.erase(it); }
            else ++it;
        }

        enabled_ = settings.enabled;
        directional_ = settings.directional;
        localDepthBias_ = (std::max)(settings.localDepthBias, 0.0f);
        localNormalBias_ = (std::max)(settings.localNormalBias, 0.0f);
        distance_ = (std::max)(settings.distance, 1.0f);
        strength_ = (std::clamp)(settings.strength, 0.0f, 1.0f);
        softness_ = (std::max)(settings.softness, 0.0f);
        depthBias_ = (std::max)(settings.depthBias, 0.0f);
        normalBias_ = (std::max)(settings.normalBias, 0.0f);

        // 影がオフでも、PBR のシェーダが読むので 1x1 は作っておく
        const int size = !(enabled_ && directional_) ? 1 : (settings.resolution <= 1024 ? 1024 : (settings.resolution <= 2048 ? 2048 : 4096));
        if (texture_.size != size) {
            if (texture_.resource) graves_.push_back({ frame, texture_ });
            texture_ = Texture{};
            CreateTexture(size);
        }
        const int spotSize = !(enabled_ && spotWanted) ? 1 : (settings.spotResolution <= 512 ? 512 : (settings.spotResolution <= 1024 ? 1024 : 2048));
        if (spotMaps_.size != spotSize) {
            if (spotMaps_.resource) graves_.push_back({ frame, spotMaps_ });
            spotMaps_ = Texture{};
            CreateArrayTexture(spotMaps_, spotSize, kMaxLocalShadows, false, kDsvSpot, L"SpotShadowMaps");
        }
        const int pointSize = !(enabled_ && pointWanted) ? 1 : (settings.pointResolution <= 256 ? 256 : (settings.pointResolution <= 512 ? 512 : 1024));
        if (pointMaps_.size != pointSize) {
            if (pointMaps_.resource) graves_.push_back({ frame, pointMaps_ });
            pointMaps_ = Texture{};
            CreateArrayTexture(pointMaps_, pointSize, kMaxLocalShadows * 6, true, kDsvPoint, L"PointShadowMaps");
        }

        // ポイント / スポットの影 : まず全部「影なし」。描いたライトだけ BeginSpotPass / BeginPointFacePass で入れる
        *localConstants_ = LocalConstants{};
        localConstants_->settings[0] = localNormalBias_;
        localConstants_->settings[1] = (std::max)(settings.softness, 0.0f);
        localConstants_->settings[2] = (std::clamp)(settings.strength, 0.0f, 1.0f);
        localConstants_->settings[3] = 2.0f / static_cast<float>(pointMaps_.size);   // 90 度の透視投影 : 距離 1 で 1 ピクセル = 2 / 解像度

        // このフレームの定数 : まず「影なし」。影を描いたら (BeginCasterPass) 中身を入れる
        if (frame != slotFrame_) {
            slotFrame_ = frame;
            slot_ = 0;
            passUsedSlot_ = false;
        }
        Constants& c = CurrentConstants();
        c.enabled = 0;
        c.texelSize = 1.0f / static_cast<float>(texture_.size);
        c.strength = strength_;
    }

    // ============================================================
    // 影を落とす物を描く
    // ============================================================
    bool ShadowMap::BeginCasterPass(const Camera& camera, const Vector3& lightDirection) {
        if (!IsDirectionalEnabled() || !constantsMapped_) return false;
        auto* dx = DirectXCommon::GetInstance();
        const uint64_t frame = dx->GetFrameCount();
        if (frame != slotFrame_) { slotFrame_ = frame; slot_ = 0; passUsedSlot_ = false; }
        else if (passUsedSlot_) slot_ = (std::min)(slot_ + 1, kSlotCount - 1);
        passUsedSlot_ = true;

        // ---- 影を出す範囲 : カメラの前方 distance までを囲む球 ----
        const Matrix4x4& view = camera.GetViewMatrix();
        const Vector3 forward = Normalized({ view.m[0][2], view.m[1][2], view.m[2][2] }, { 0.0f, 0.0f, 1.0f });
        const float radius = distance_ * 0.5f;
        const Vector3 eyePosition = camera.GetWorldPosition();
        Vector3 center = { eyePosition.x + forward.x * radius, eyePosition.y + forward.y * radius, eyePosition.z + forward.z * radius };

        // ---- 光の向きの座標軸 (z = 光が進む向き) ----
        const Vector3 z = Normalized(lightDirection, { 0.0f, -1.0f, 0.0f });
        const Vector3 up = std::fabs(z.y) > 0.99f ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
        const Vector3 x = Normalized(Cross(up, z), { 1.0f, 0.0f, 0.0f });
        const Vector3 y = Cross(z, x);

        // カメラが動いても影がちらつかないよう、範囲の中心をシャドウマップの 1 ピクセル単位にそろえる
        const float texelWorld = (radius * 2.0f) / static_cast<float>(texture_.size);
        const float cx = Dot(center, x), cy = Dot(center, y);
        const float sx = std::floor(cx / texelWorld) * texelWorld - cx;
        const float sy = std::floor(cy / texelWorld) * texelWorld - cy;
        center = { center.x + x.x * sx + y.x * sy, center.y + x.y * sx + y.y * sy, center.z + x.z * sx + y.z * sy };

        // 範囲の外 (後ろ) にある高い物の影も入るよう、光の始まりを手前に下げる
        const float back = radius * 2.0f;
        const Vector3 eye = { center.x - z.x * (radius + back), center.y - z.y * (radius + back), center.z - z.z * (radius + back) };
        const float nearZ = 0.0f;
        const float farZ = radius * 2.0f + back;

        // ビュー行列 (左手系、行ベクトル : LookAtLH と同じ)
        Matrix4x4 lightView = Matrix4x4::MakeIdentity();
        lightView.m[0][0] = x.x; lightView.m[0][1] = y.x; lightView.m[0][2] = z.x; lightView.m[0][3] = 0.0f;
        lightView.m[1][0] = x.y; lightView.m[1][1] = y.y; lightView.m[1][2] = z.y; lightView.m[1][3] = 0.0f;
        lightView.m[2][0] = x.z; lightView.m[2][1] = y.z; lightView.m[2][2] = z.z; lightView.m[2][3] = 0.0f;
        lightView.m[3][0] = -Dot(x, eye); lightView.m[3][1] = -Dot(y, eye); lightView.m[3][2] = -Dot(z, eye); lightView.m[3][3] = 1.0f;
        // 正射影 (OrthoOffCenterLH : 奥行き near〜far → 0〜1)
        Matrix4x4 lightProjection = Matrix4x4::MakeIdentity();
        lightProjection.m[0][0] = 1.0f / radius;
        lightProjection.m[1][1] = 1.0f / radius;
        lightProjection.m[2][2] = 1.0f / (farZ - nearZ);
        lightProjection.m[3][2] = -nearZ / (farZ - nearZ);

        Constants& c = CurrentConstants();
        c.lightViewProjection = Matrix4x4::Multiply(lightView, lightProjection);
        lightViewProjection_ = c.lightViewProjection;
        c.texelSize = 1.0f / static_cast<float>(texture_.size);
        c.depthBias = depthBias_;
        c.normalBias = normalBias_ * texelWorld;
        c.strength = strength_;
        c.softness = softness_;
        c.enabled = 1;
        c.radius = radius;
        c.center = center;

        // ---- 描画先をシャドウマップに ----
        ToDepthWrite(texture_);
        BeginDepthPass(DsvHandle(kDsvDirectional), texture_.size);
        return true;
    }

    void ShadowMap::EndCasterPass() {
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        ToShaderResource(texture_);
        // 描画先をシーンの画面に戻す (SceneObjectManager::Draw はシーンテクスチャに描いている)
        Renderer::GetInstance()->GetSceneTexture().BindAsRenderTarget();
        cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
        cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
    }

    // ============================================================
    // ポイントライト・スポットライトの影
    // ============================================================
    void ShadowMap::BeginLocalPasses() {
        ToDepthWrite(spotMaps_);
        ToDepthWrite(pointMaps_);
    }

    D3D12_GPU_VIRTUAL_ADDRESS ShadowMap::BeginSpotPass(int index, const Vector3& position, const Vector3& direction, float angleDegrees, float range) {
        if (!IsEnabled() || index < 0 || index >= kMaxLocalShadows || spotMaps_.size <= 1 || !localConstants_) return 0;
        range = (std::max)(range, 0.1f);
        // 光の円錐より少し広く (ふちのぼかしが切れないように)
        const float fov = (std::min)((std::max)(angleDegrees, 1.0f) * 2.0f * 1.1f, 170.0f) * 3.14159265f / 180.0f;
        const float nearZ = LocalNear(range);
        const Vector3 forward = Normalized(direction, { 0.0f, -1.0f, 0.0f });
        const Vector3 up = std::fabs(forward.y) > 0.99f ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
        const Matrix4x4 viewProjection = Matrix4x4::Multiply(LookAt(position, forward, up), Perspective(fov, nearZ, range));
        const D3D12_GPU_VIRTUAL_ADDRESS address = PushPassViewProjection(viewProjection);
        if (address == 0) return 0;

        localConstants_->spotViewProjection[index] = viewProjection;
        localConstants_->spotParams[index][0] = 1.0f;
        localConstants_->spotParams[index][1] = localDepthBias_;
        localConstants_->spotParams[index][2] = 2.0f * std::tan(fov * 0.5f) / static_cast<float>(spotMaps_.size);
        BeginDepthPass(DsvHandle(kDsvSpot + index), spotMaps_.size);
        return address;
    }

    D3D12_GPU_VIRTUAL_ADDRESS ShadowMap::BeginPointFacePass(int index, int face, const Vector3& position, float range) {
        if (!IsEnabled() || index < 0 || index >= kMaxLocalShadows || face < 0 || face >= 6 || pointMaps_.size <= 1 || !localConstants_) return 0;
        range = (std::max)(range, 0.1f);
        // キューブの面の向きと上 (D3D のキューブマップの決まり。読むときの向きと合わせる)
        static const Vector3 kForward[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        static const Vector3 kUp[6] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
        const float nearZ = LocalNear(range);
        const Matrix4x4 viewProjection = Matrix4x4::Multiply(LookAt(position, kForward[face], kUp[face]),
            Perspective(3.14159265f * 0.5f, nearZ, range));
        const D3D12_GPU_VIRTUAL_ADDRESS address = PushPassViewProjection(viewProjection);
        if (address == 0) return 0;

        localConstants_->pointParams[index][0] = 1.0f;
        localConstants_->pointParams[index][1] = nearZ;
        localConstants_->pointParams[index][2] = range;
        localConstants_->pointParams[index][3] = localDepthBias_;
        BeginDepthPass(DsvHandle(kDsvPoint + index * 6 + face), pointMaps_.size);
        return address;
    }

    void ShadowMap::EndLocalPasses() {
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        ToShaderResource(spotMaps_);
        ToShaderResource(pointMaps_);
        Renderer::GetInstance()->GetSceneTexture().BindAsRenderTarget();
        cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
        cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
    }

    // ============================================================
    // パイプライン
    // ============================================================
    ID3D12RootSignature* ShadowMap::GetCasterRootSignature() {
        if (!casterRootSignature_) {
            RootSignatureBuilder builder;
            builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
                .AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX)   // 0 VS b0 : ワールド行列
                .AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX);  // 1 VS b1 : 光から見た画面への変換
            casterRootSignature_ = builder.Build(DirectXCommon::GetInstance()->GetDevice().Get(), "ShadowCasterRootSignature");
        }
        return casterRootSignature_.Get();
    }

    ID3D12PipelineState* ShadowMap::GetCasterPipelineState() {
        if (!casterPipelineState_) {
            auto* dx = DirectXCommon::GetInstance();
            D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
            inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
            inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
            inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
            // 頂点シェーダは普通のモデルと同じ (b1 に光から見た変換を渡す)。ピクセルシェーダは無し (奥行きだけ書く)
            auto vs = dx->CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");

            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = GetCasterRootSignature();
            desc.InputLayout = { inputElements, _countof(inputElements) };
            desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
            // 片面だけの板 (プリミティブの Plane など) も影を落とせるよう、裏も描く。縞模様は傾きに応じたずらしで防ぐ
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.RasterizerState.SlopeScaledDepthBias = 1.5f;
            desc.RasterizerState.DepthClipEnable = FALSE;   // 光の始まりより手前の物も、一番手前に押しつけて影を落とす
            desc.DepthStencilState.DepthEnable = TRUE;
            desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
            desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
            desc.NumRenderTargets = 0;
            desc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.SampleDesc.Count = 1;
            desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
            const HRESULT hr = dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&casterPipelineState_));
            assert(SUCCEEDED(hr));
            (void)hr;
        }
        return casterPipelineState_.Get();
    }

    ID3D12RootSignature* ShadowMap::GetReceiverRootSignature() {
        if (!receiverRootSignature_) {
            // DirectXCommon::InitializePipeline の Object3D と同じ並び + 影
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            sampler.MaxLOD = D3D12_FLOAT32_MAX;
            sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            RootSignatureBuilder builder;
            builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
                .AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)   // 0 PS b0 : マテリアル
                .AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX)  // 1 VS b0 : ワールド行列
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL) // 2 PS t0 : テクスチャ
                .AddCBV(1, D3D12_SHADER_VISIBILITY_PIXEL)   // 3 PS b1 : ライト
                .AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX)  // 4 VS b1 : ビュー × プロジェクション
                .AddCBV(2, D3D12_SHADER_VISIBILITY_PIXEL)   // 5 PS b2 : カメラ
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, D3D12_SHADER_VISIBILITY_PIXEL) // 6 PS t1 : シャドウマップ
                .AddCBV(3, D3D12_SHADER_VISIBILITY_PIXEL)   // 7 PS b3 : 影
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, D3D12_SHADER_VISIBILITY_PIXEL) // 8 PS t2 : スポットライトの影
                .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 1, D3D12_SHADER_VISIBILITY_PIXEL) // 9 PS t3 : ポイントライトの影
                .AddCBV(4, D3D12_SHADER_VISIBILITY_PIXEL)   // 10 PS b4 : ポイント / スポットの影の設定
                .AddStaticSampler(sampler)
                .AddStaticSampler(MakeComparisonSampler(1));
            receiverRootSignature_ = builder.Build(DirectXCommon::GetInstance()->GetDevice().Get(), "ShadowReceiverRootSignature");
        }
        return receiverRootSignature_.Get();
    }

    // ============================================================
    // 終了
    // ============================================================
    void ShadowMap::Finalize() {
        for (Grave& grave : graves_) ReleaseTexture(grave.texture);
        graves_.clear();
        ReleaseTexture(texture_);
        ReleaseTexture(spotMaps_);
        ReleaseTexture(pointMaps_);
        if (localConstantsResource_) localConstantsResource_->Unmap(0, nullptr);
        if (passResource_) passResource_->Unmap(0, nullptr);
        localConstantsResource_.Reset();
        passResource_.Reset();
        localConstants_ = nullptr;
        passMapped_ = nullptr;
        passFrame_ = UINT64_MAX;
        if (constantsResource_) constantsResource_->Unmap(0, nullptr);
        constantsResource_.Reset();
        constantsMapped_ = nullptr;
        dsvHeap_.Reset();
        casterPipelineState_.Reset();
        casterRootSignature_.Reset();
        receiverRootSignature_.Reset();
        slotFrame_ = UINT64_MAX;
    }

} // namespace EGGEngine
