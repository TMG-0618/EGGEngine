#include "EGGEngine/Renderer/Water/WaterRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/PBR/Environment.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"

namespace EGGEngine {

    // ============================================================
    // WaterRippleField : 歩いた跡の波
    // ============================================================
    WaterRippleField::~WaterRippleField() {
        if (buffer_ && mapped_) buffer_->Unmap(0, nullptr);
        mapped_ = nullptr;
        // GPU がまだ前のフレームで読んでいるかもしれないので、すぐには消さない
        if (buffer_) DirectXCommon::GetInstance()->ReleaseResourceLater(buffer_);
        buffer_.Reset();
    }

    void WaterRippleField::Configure(int resolution, float area) {
        resolution = std::clamp(resolution, 16, 256);
        area = (std::max)(area, 1.0f);
        if (resolution == resolution_ && area == area_ && buffer_) return;
        resolution_ = resolution;
        area_ = area;
        cellSize_ = area / static_cast<float>(resolution);
        const size_t count = static_cast<size_t>(resolution) * static_cast<size_t>(resolution);
        previous_.assign(count, 0.0f);
        current_.assign(count, 0.0f);
        next_.assign(count, 0.0f);
        placed_ = false;
        accumulator_ = 0.0f;
        blend_ = 1.0f;

        if (buffer_ && mapped_) buffer_->Unmap(0, nullptr);
        mapped_ = nullptr;
        if (buffer_) DirectXCommon::GetInstance()->ReleaseResourceLater(buffer_);
        buffer_ = DirectXCommon::GetInstance()->CreateBufferResource(count * sizeof(float) * 2);
        if (buffer_) {
            buffer_->SetName(L"WaterRipple");
            buffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped_));
        }
    }

    void WaterRippleField::Recenter(float focusX, float focusZ) {
        // focus がマスの真ん中に来るように、マス 0 の番号を決める
        const int cellX = static_cast<int>(std::floor(focusX / cellSize_)) - resolution_ / 2;
        const int cellZ = static_cast<int>(std::floor(focusZ / cellSize_)) - resolution_ / 2;
        if (!placed_) {
            originCellX_ = cellX;
            originCellZ_ = cellZ;
            placed_ = true;
            return;
        }
        const int dx = cellX - originCellX_;
        const int dz = cellZ - originCellZ_;
        if (dx == 0 && dz == 0) return;
        // 中身を動いた分だけずらす (ワールドに止まったまま。はみ出した所は 0)
        const int n = resolution_;
        auto shift = [&](std::vector<float>& field) {
            std::fill(next_.begin(), next_.end(), 0.0f);
            for (int z = 0; z < n; ++z) {
                const int sz = z + dz;
                if (sz < 0 || sz >= n) continue;
                for (int x = 0; x < n; ++x) {
                    const int sx = x + dx;
                    if (sx < 0 || sx >= n) continue;
                    next_[static_cast<size_t>(z) * n + x] = field[static_cast<size_t>(sz) * n + sx];
                }
            }
            field.swap(next_);
        };
        shift(previous_);
        shift(current_);
        originCellX_ = cellX;
        originCellZ_ = cellZ;
    }

    // 押す : その所を、まるく押し下げる (ふちはなめらかに)
    void WaterRippleField::Push(const Disturbance& d) {
        const int n = resolution_;
        const float gx = (d.x / cellSize_) - static_cast<float>(originCellX_) - 0.5f;
        const float gz = (d.z / cellSize_) - static_cast<float>(originCellZ_) - 0.5f;
        const float r = (std::max)(d.radius / cellSize_, 1.0f);
        const int x0 = (std::max)(1, static_cast<int>(std::floor(gx - r)));
        const int x1 = (std::min)(n - 2, static_cast<int>(std::ceil(gx + r)));
        const int z0 = (std::max)(1, static_cast<int>(std::floor(gz - r)));
        const int z1 = (std::min)(n - 2, static_cast<int>(std::ceil(gz + r)));
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                const float ddx = static_cast<float>(x) - gx, ddz = static_cast<float>(z) - gz;
                const float t = 1.0f - std::sqrt(ddx * ddx + ddz * ddz) / r;
                if (t <= 0.0f) continue;
                current_[static_cast<size_t>(z) * n + x] -= d.amount * t * t * (3.0f - 2.0f * t);
            }
        }
    }

    void WaterRippleField::AddImpulse(float x, float z, float radius, float amount) {
        if (impulses_.size() >= 256) return;
        impulses_.push_back(Disturbance{ x, z, radius, amount });
    }

    void WaterRippleField::Step(float damping, const std::vector<Disturbance>& disturbances) {
        const int n = resolution_;
        // 押す : 動く物の所を、まるく押し下げる
        for (const Disturbance& d : disturbances) Push(d);
        // 波の方程式 : 次 = (となり 4 つの和) / 2 - 前。消えていくように少しずつ小さくする
        //   範囲のふち (外から 4 マス) は、波が跳ね返らないように強く消す
        for (int z = 1; z < n - 1; ++z) {
            const float edgeZ = static_cast<float>((std::min)(z, n - 1 - z));
            for (int x = 1; x < n - 1; ++x) {
                const size_t i = static_cast<size_t>(z) * n + x;
                float h = (current_[i - 1] + current_[i + 1] + current_[i - n] + current_[i + n]) * 0.5f - previous_[i];
                h *= damping;
                const float edge = (std::min)(static_cast<float>((std::min)(x, n - 1 - x)), edgeZ);
                if (edge < 4.0f) h *= 0.6f + 0.1f * edge;
                next_[i] = std::clamp(h, -0.6f, 0.6f);
            }
        }
        previous_.swap(current_);
        current_.swap(next_);
        // ふちの 1 マスは 0 のまま
        for (int k = 0; k < n; ++k) {
            current_[static_cast<size_t>(k)] = 0.0f;
            current_[static_cast<size_t>(n - 1) * n + k] = 0.0f;
            current_[static_cast<size_t>(k) * n] = 0.0f;
            current_[static_cast<size_t>(k) * n + n - 1] = 0.0f;
        }
    }

    void WaterRippleField::Update(float dt, float focusX, float focusZ, float speed, float decay, const std::vector<Disturbance>& disturbances) {
        if (resolution_ <= 0) return;
        Recenter(focusX, focusZ);
        // 1 回だけ押す物 (しぶき・飛び込み)
        for (const Disturbance& d : impulses_) Push(d);
        impulses_.clear();
        if (dt <= 0.0f) return;
        // 1 ステップで約 0.7 マス進む → 1 秒のステップの数 = 速さ / (マス × 0.7)
        const float stepsPerSecond = std::clamp(speed / (cellSize_ * 0.7071f), 5.0f, 240.0f);
        const float stepTime = 1.0f / stepsPerSecond;
        const float damping = std::exp(-decay * stepTime);
        accumulator_ = (std::min)(accumulator_ + dt, stepTime * 8.0f);     // 重いフレームでも、まとめて 8 ステップまで
        // このフレームに押す量を、ステップに分けて入れる (1 秒あたり amount × 60 になる量)
        std::vector<Disturbance> perStep = disturbances;
        for (Disturbance& d : perStep) d.amount *= 60.0f * stepTime;
        while (accumulator_ >= stepTime) {
            Step(damping, perStep);
            accumulator_ -= stepTime;
        }
        blend_ = std::clamp(accumulator_ / stepTime, 0.0f, 1.0f);
    }

    void WaterRippleField::Upload() {
        if (!mapped_) return;
        const size_t count = current_.size();
        for (size_t i = 0; i < count; ++i) {
            mapped_[i * 2 + 0] = previous_[i];
            mapped_[i * 2 + 1] = current_[i];
        }
    }

    D3D12_GPU_VIRTUAL_ADDRESS WaterRippleField::GetBufferAddress() const {
        return buffer_ ? buffer_->GetGPUVirtualAddress() : 0;
    }

    // ============================================================
    // WaterRenderer
    // ============================================================
    namespace {
        D3D12_STATIC_SAMPLER_DESC MakeWaterSampler(UINT shaderRegister) {
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            sampler.MaxLOD = D3D12_FLOAT32_MAX;
            sampler.ShaderRegister = shaderRegister;
            sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            return sampler;
        }

        void Transition(ID3D12GraphicsCommandList* cmd, ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = resource;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = before;
            barrier.Transition.StateAfter = after;
            cmd->ResourceBarrier(1, &barrier);
        }
    }

    WaterRenderer& WaterRenderer::Get() {
        static WaterRenderer instance;
        return instance;
    }

    bool WaterRenderer::Create() {
        auto* dx = DirectXCommon::GetInstance();
        RootSignatureBuilder builder;
        builder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL)        // 0 : b0 水の定数
            .AddCBV(1, D3D12_SHADER_VISIBILITY_ALL)           // 1 : b1 カメラ (ビュー × プロジェクション・位置・雨)
            .AddCBV(2, D3D12_SHADER_VISIBILITY_PIXEL)         // 2 : b2 環境
            .AddSRV(0, D3D12_SHADER_VISIBILITY_ALL)           // 3 : t0 歩いた跡の波の高さ (バッファ)
            .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, D3D12_SHADER_VISIBILITY_PIXEL)   // 4 : t1 環境マップ
            .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, D3D12_SHADER_VISIBILITY_PIXEL)   // 5 : t2 シーンの奥行き
            .AddStaticSampler(MakeWaterSampler(0));
        rootSignature_ = builder.Build(dx->GetDevice().Get(), "WaterRootSignature");
        if (!rootSignature_) return false;

        auto vs = dx->CompileShader(L"EngineResources/Shaders/Water.VS.hlsl", L"vs_6_0");
        auto ps = dx->CompileShader(L"EngineResources/Shaders/Water.PS.hlsl", L"ps_6_0");
        if (!vs || !ps) return false;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = rootSignature_.Get();
        desc.InputLayout = { nullptr, 0 };      // 頂点バッファなし (SV_VertexID だけ)
        desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;     // 水の中からも見える
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.SampleDesc.Count = 1;
        desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.NumRenderTargets = 1;
        // 奥行きは見るが書かない (描く間、奥行きバッファはシェーダーからも読む)
        desc.DepthStencilState.DepthEnable = TRUE;
        desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        // アルファを掛けた色 : 色 + 下の物 × (1 − a)
        D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = TRUE;
        blend.SrcBlend = D3D12_BLEND_ONE;
        blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
        blend.DestBlendAlpha = D3D12_BLEND_ONE;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;   // シーンの画面
        if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_)))) return false;
        desc.RTVFormats[0] = PostProcess::kHDRFormat;            // ポストプロセスの HDR
        if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&hdrPipeline_)))) return false;

        constants_ = dx->CreateBufferResource(static_cast<size_t>(kSlotSize) * kSlots);
        emptyRipple_ = dx->CreateBufferResource(256);
        if (!constants_ || !emptyRipple_) return false;
        constants_->SetName(L"WaterConstants");
        constants_->Map(0, nullptr, reinterpret_cast<void**>(&mapped_));
        void* zero = nullptr;
        if (SUCCEEDED(emptyRipple_->Map(0, nullptr, &zero)) && zero) {
            std::memset(zero, 0, 256);
            emptyRipple_->Unmap(0, nullptr);
        }
        return mapped_ != nullptr;
    }

    void WaterRenderer::EnsureDepthView() {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Resource* depth = dx->GetDepthStencilResource();
        if (!depth || depth == depthResource_.Get()) return;
        // 奥行きバッファが作り直された (ウィンドウの大きさを変えた) : 同じ番号に SRV を作り直す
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

    void WaterRenderer::Render(const Camera& camera, WaterConstants constants, const WaterRippleField* ripple) {
        if (failed_ || !camera.GetConstBuffer()) return;
        Environment& environment = Environment::Get();
        if (!environment.IsReady() || environment.GetConstantsAddress() == 0) return;   // 環境 (空の映り込み) ができるまで待つ
        if (!pipeline_ && !Create()) {
            failed_ = true;     // シェーダーが無い・作れない : 毎フレーム作り直さない
            return;
        }
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();

        // ---- シーンの奥行き (水の厚さ) ----
        EnsureDepthView();
        ID3D12Resource* depth = depthResource_.Get();
        if (depth && depthSrv_.ptr != 0) constants.flags |= 1u;
        // ---- 歩いた跡の波 ----
        D3D12_GPU_VIRTUAL_ADDRESS rippleAddress = emptyRipple_->GetGPUVirtualAddress();
        if (ripple && ripple->IsReady()) {
            constants.flags |= 2u;
            rippleAddress = ripple->GetBufferAddress();
            constants.rippleOrigin[0] = ripple->GetOriginX();
            constants.rippleOrigin[1] = ripple->GetOriginZ();
            constants.rippleCellSize = ripple->GetCellSize();
            constants.rippleResolution = static_cast<uint32_t>(ripple->GetResolution());
            constants.rippleBlend = ripple->GetBlend();
        }
        // ---- 奥行き → カメラからの距離 (プロジェクション行列の z の列) ----
        const Matrix4x4& projection = camera.GetProjectionMatrix();
        constants.projectionM22 = projection.m[2][2];
        constants.projectionM32 = projection.m[3][2];

        const uint32_t offset = slot_ * kSlotSize;
        std::memcpy(mapped_ + offset, &constants, sizeof(WaterConstants));
        slot_ = (slot_ + 1) % kSlots;

        // 奥行きバッファを、描く間だけ「奥行きを見る + シェーダーで読む」状態にする (書かない PSO なので両立できる)
        const D3D12_RESOURCE_STATES readState = D3D12_RESOURCE_STATE_DEPTH_READ | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        if (constants.flags & 1u) Transition(cmd.Get(), depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, readState);

        cmd->SetGraphicsRootSignature(rootSignature_.Get());
        cmd->SetPipelineState(PostProcess::IsHDRPass() ? hdrPipeline_.Get() : pipeline_.Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRootConstantBufferView(0, constants_->GetGPUVirtualAddress() + offset);
        cmd->SetGraphicsRootConstantBufferView(1, camera.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(2, environment.GetConstantsAddress());
        cmd->SetGraphicsRootShaderResourceView(3, rippleAddress);
        cmd->SetGraphicsRootDescriptorTable(4, environment.GetEnvironmentMap());
        // 奥行きを読まないとき (無いとき) は、何かの SRV を入れておく (シェーダーは読まない)
        cmd->SetGraphicsRootDescriptorTable(5, (constants.flags & 1u) ? depthSrv_ : environment.GetWhiteTexture());
        const uint32_t resolution = static_cast<uint32_t>((std::max)(constants.gridResolution, 1.0f));
        cmd->DrawInstanced(resolution * resolution * 6u, 1, 0, 0);

        if (constants.flags & 1u) Transition(cmd.Get(), depth, readState, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    }

    void WaterRenderer::Finalize() {
        if (constants_ && mapped_) constants_->Unmap(0, nullptr);
        mapped_ = nullptr;
        constants_.Reset();
        emptyRipple_.Reset();
        pipeline_.Reset();
        hdrPipeline_.Reset();
        rootSignature_.Reset();
        if (depthSrvIndex_ != UINT32_MAX) DirectXCommon::GetInstance()->GetSRVManager().Free(depthSrvIndex_);
        depthSrvIndex_ = UINT32_MAX;
        depthSrv_ = {};
        depthResource_.Reset();
        slot_ = 0;
        failed_ = false;
    }

} // namespace EGGEngine
