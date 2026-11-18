#include "EGGEngine/Renderer/Water/WaterSplash.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/PBR/Environment.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"

namespace EGGEngine {

    namespace {
        constexpr float kGravity = 9.8f;
        constexpr float kPi = 3.14159265f;
        constexpr uint32_t kConstantSlots = 16;
        constexpr uint32_t kConstantSlotSize = 256;

        // 描く物 (全部の WaterSplash で 1 つ)
        struct SplashPipeline {
            Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature;
            Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
            Microsoft::WRL::ComPtr<ID3D12PipelineState> hdrPipeline;
            Microsoft::WRL::ComPtr<ID3D12Resource> constants;
            uint8_t* mapped = nullptr;
            uint32_t slot = 0;
            bool failed = false;

            bool Create() {
                auto* dx = DirectXCommon::GetInstance();
                RootSignatureBuilder builder;
                builder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL)      // 0 : b0 しぶきの定数
                    .AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX)      // 1 : b1 カメラ
                    .AddCBV(2, D3D12_SHADER_VISIBILITY_PIXEL)       // 2 : b2 環境 (明るさ・露出)
                    .AddSRV(0, D3D12_SHADER_VISIBILITY_VERTEX);     // 3 : t0 粒 (バッファ)
                rootSignature = builder.Build(dx->GetDevice().Get(), "SplashRootSignature");
                if (!rootSignature) return false;
                auto vs = dx->CompileShader(L"EngineResources/Shaders/Splash.VS.hlsl", L"vs_6_0");
                auto ps = dx->CompileShader(L"EngineResources/Shaders/Splash.PS.hlsl", L"ps_6_0");
                if (!vs || !ps) return false;

                D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
                desc.pRootSignature = rootSignature.Get();
                desc.InputLayout = { nullptr, 0 };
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
                desc.DepthStencilState.DepthEnable = TRUE;
                desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
                desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
                D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
                blend.BlendEnable = TRUE;
                blend.SrcBlend = D3D12_BLEND_ONE;                   // アルファを掛けた色
                blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
                blend.BlendOp = D3D12_BLEND_OP_ADD;
                blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
                blend.DestBlendAlpha = D3D12_BLEND_ONE;
                blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
                blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
                desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline)))) return false;
                desc.RTVFormats[0] = PostProcess::kHDRFormat;
                if (FAILED(dx->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&hdrPipeline)))) return false;

                constants = dx->CreateBufferResource(static_cast<size_t>(kConstantSlotSize) * kConstantSlots);
                if (!constants) return false;
                constants->SetName(L"SplashConstants");
                constants->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
                return mapped != nullptr;
            }

            void Release() {
                if (constants && mapped) constants->Unmap(0, nullptr);
                mapped = nullptr;
                constants.Reset();
                pipeline.Reset();
                hdrPipeline.Reset();
                rootSignature.Reset();
                slot = 0;
                failed = false;
            }
        };
        SplashPipeline gPipeline;
    }

    WaterSplash::~WaterSplash() {
        if (buffer_ && mapped_) buffer_->Unmap(0, nullptr);
        mapped_ = nullptr;
        if (buffer_) DirectXCommon::GetInstance()->ReleaseResourceLater(buffer_);
        buffer_.Reset();
    }

    void WaterSplash::Spawn(const Style& style, const Vector3& position, const Vector3& velocity, float size, float life) {
        if (droplets_.size() >= kMaxDroplets) return;
        Droplet d;
        d.position = position;
        d.velocity = velocity;
        d.size = size;
        d.life = life;
        d.surfaceY = style.surfaceY;
        d.waterKey = style.waterKey;
        droplets_.push_back(d);
    }

    void WaterSplash::EmitImpact(const Style& style, const Vector3& point, float radius, const Vector3& velocity) {
        if (style.strength <= 0.0f) return;
        radius = std::clamp(radius, 0.03f, 4.0f);
        // 当たる強さ : 下向きの速さが主。横に滑り込むときは少しだけ
        const float down = (std::max)(-velocity.y, 0.0f);
        const float sideways = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        const float speed = std::sqrt(down * down + 0.3f * sideways * sideways);
        if (speed < 0.5f) return;

        // 粒の数 : 半径 × 速さに比例。飛ぶ速さ : 速さに比例し、大きい物ほど少し高く
        const int count = std::clamp(static_cast<int>(30.0f * style.strength * std::pow(radius / 0.25f, 0.8f) * speed), 4, 400);
        const float launch = (std::min)(style.strength * 0.55f * speed * (1.0f + 0.35f * std::log2(1.0f + radius * 2.0f)), 14.0f);
        const Vector3 carry{ velocity.x * 0.25f, 0.0f, velocity.z * 0.25f };   // 物の横の動きを少し受け継ぐ
        const float baseSize = style.size * (1.0f + 0.5f * (std::min)(radius, 2.0f));

        // 王冠 : 物のふちの輪から、上と外へ
        for (int i = 0; i < count; ++i) {
            const float angle = Random(0.0f, 2.0f * kPi);
            const Vector3 out{ std::cos(angle), 0.0f, std::sin(angle) };
            const float ring = radius * Random(0.6f, 1.05f);
            const float up = launch * Random(0.35f, 1.0f);
            const float outward = launch * Random(0.15f, 0.55f);
            const Vector3 start = point + out * ring + Vector3{ 0.0f, 0.01f, 0.0f };
            const Vector3 v = out * outward + Vector3{ 0.0f, up, 0.0f } + carry;
            Spawn(style, start, v, baseSize * Random(0.6f, 1.4f), 3.0f);
        }
        // 水柱 : 速く落ちた物は、穴が閉じるときに真ん中から細く高く上がる
        if (down > 3.0f) {
            const int jet = std::clamp(static_cast<int>(down * 1.5f), 3, 16);
            for (int i = 0; i < jet; ++i) {
                const Vector3 start = point + Vector3{ Random(-0.3f, 0.3f) * radius, 0.0f, Random(-0.3f, 0.3f) * radius };
                const Vector3 v{ Random(-0.3f, 0.3f), launch * Random(1.1f, 1.45f), Random(-0.3f, 0.3f) };
                Spawn(style, start, v, baseSize * Random(0.8f, 1.6f), 3.0f);
            }
        }
    }

    void WaterSplash::EmitWake(const Style& style, const Vector3& front, float radius, const Vector3& velocity, float amount, float dt) {
        if (style.strength <= 0.0f || amount <= 0.0f || dt <= 0.0f) return;
        const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        if (speed < 0.4f) return;
        radius = std::clamp(radius, 0.03f, 4.0f);
        // 1 秒に出す数 : 速さ × 大きさに比例
        wakeCarry_ += amount * style.strength * 25.0f * speed * (std::max)(radius / 0.25f, 0.3f) * dt;
        const Vector3 forward{ velocity.x / speed, 0.0f, velocity.z / speed };
        const Vector3 side{ -forward.z, 0.0f, forward.x };
        while (wakeCarry_ >= 1.0f) {
            wakeCarry_ -= 1.0f;
            const float across = Random(-1.0f, 1.0f);
            const Vector3 start = front + side * (across * radius) + Vector3{ 0.0f, 0.01f, 0.0f };
            // 前と横へ、低く跳ねる (高さは速さに比例)
            const float up = style.strength * speed * Random(0.25f, 0.6f);
            const Vector3 v = forward * (speed * Random(0.5f, 1.0f)) + side * (across * speed * Random(0.2f, 0.6f)) + Vector3{ 0.0f, up, 0.0f };
            Spawn(style, start, v, style.size * Random(0.5f, 1.0f), 1.5f);
        }
    }

    void WaterSplash::Update(float dt, const std::function<void(uint64_t, float, float, float)>& onLand) {
        if (dt <= 0.0f) return;
        const float drag = std::exp(-0.6f * dt);     // 空気の抵抗 (少し)
        size_t write = 0;
        for (size_t i = 0; i < droplets_.size(); ++i) {
            Droplet d = droplets_[i];
            d.velocity.y -= kGravity * dt;
            d.velocity = d.velocity * drag;
            d.position = d.position + d.velocity * dt;
            d.age += dt;
            // 水面より下に来た (落ちてきた) : 消える。落ちた所に小さな波紋
            if (d.velocity.y < 0.0f && d.position.y <= d.surfaceY) {
                if (onLand) onLand(d.waterKey, d.position.x, d.position.z, d.size);
                continue;
            }
            if (d.age >= d.life) continue;
            droplets_[write++] = d;
        }
        droplets_.resize(write);
    }

    void WaterSplash::Render(const Camera& camera, uint64_t waterKey, SplashConstants look) {
        if (droplets_.empty() || !camera.GetConstBuffer()) return;
        Environment& environment = Environment::Get();
        if (!environment.IsReady() || environment.GetConstantsAddress() == 0) return;
        if (gPipeline.failed) return;
        if (!gPipeline.pipeline && !gPipeline.Create()) {
            gPipeline.failed = true;
            return;
        }
        auto* dx = DirectXCommon::GetInstance();
        if (!buffer_) {
            buffer_ = dx->CreateBufferResource(static_cast<size_t>(kMaxDroplets) * 32);
            if (!buffer_) return;
            buffer_->SetName(L"WaterSplashDroplets");
            buffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped_));
        }
        if (!mapped_) return;

        // この水の粒を、バッファの続きに書く (位置・大きさ、速さ・濃さ)
        const uint32_t first = written_;
        float* out = reinterpret_cast<float*>(mapped_ + static_cast<size_t>(first) * 32);
        uint32_t count = 0;
        for (const Droplet& d : droplets_) {
            if (d.waterKey != waterKey) continue;
            if (first + count >= kMaxDroplets) break;
            // 生まれたばかりと、消える前は薄く
            const float alpha = (std::min)(1.0f, d.age * 20.0f) * (1.0f - (std::max)(0.0f, (d.age - d.life * 0.8f) / (d.life * 0.2f)));
            out[0] = d.position.x; out[1] = d.position.y; out[2] = d.position.z; out[3] = d.size;
            out[4] = d.velocity.x; out[5] = d.velocity.y; out[6] = d.velocity.z; out[7] = alpha;
            out += 8;
            ++count;
        }
        if (count == 0) return;
        written_ = first + count;
        look.dropletCount = count;

        const uint32_t offset = gPipeline.slot * kConstantSlotSize;
        std::memcpy(gPipeline.mapped + offset, &look, sizeof(SplashConstants));
        gPipeline.slot = (gPipeline.slot + 1) % kConstantSlots;

        auto cmd = dx->GetCommandList();
        cmd->SetGraphicsRootSignature(gPipeline.rootSignature.Get());
        cmd->SetPipelineState(PostProcess::IsHDRPass() ? gPipeline.hdrPipeline.Get() : gPipeline.pipeline.Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRootConstantBufferView(0, gPipeline.constants->GetGPUVirtualAddress() + offset);
        cmd->SetGraphicsRootConstantBufferView(1, camera.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(2, environment.GetConstantsAddress());
        cmd->SetGraphicsRootShaderResourceView(3, buffer_->GetGPUVirtualAddress() + static_cast<uint64_t>(first) * 32);
        cmd->DrawInstanced(6, count, 0, 0);
    }

    void WaterSplash::FinalizeRenderer() {
        gPipeline.Release();
    }

} // namespace EGGEngine
