#include "EGGEngine/Renderer/Intro/LogoIntro3D.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/DirectXCommon/RootSignatureBuilder/RootSignatureBuilder.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/TextureManager/TextureManager.h"

namespace EGGEngine {

    namespace {
        constexpr const char* kDataPath = "EngineResources/Logo3D/EGGLogoIntro.bin";
        constexpr const char* kTexturePaths[2][2] = {
            { "EngineResources/Logo3D/EGGLogo_Emblem_Normal.png", "EngineResources/Logo3D/EGGLogo_Emblem_MetallicRoughness.png" },
            { "EngineResources/Logo3D/EGGLogo_Wordmark_Normal.png", "EngineResources/Logo3D/EGGLogo_Wordmark_MetallicRoughness.png" },
        };
        constexpr uint32_t kVertexFloats = 10;      // 位置 3 / 法線 3 / UV 2 / 届く時刻 1 / 部品 1
        constexpr uint32_t kParticleFloats = 16;

        struct Header {
            char magic[4];
            uint32_t version;
            uint32_t vertexCount, indexCount, particleCount;
            uint32_t submesh[2][2];
            float floorY;
            float lastArrival;
        };
        static_assert(sizeof(Header) == 44, "EGGLogoIntro.bin のヘッダ");

        struct Vec3 { float x, y, z; };
        Vec3 Sub(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
        Vec3 Cross(Vec3 a, Vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
        float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
        Vec3 Normalize(Vec3 v) { const float l = std::sqrt(Dot(v, v)); return l > 0.0f ? Vec3{ v.x / l, v.y / l, v.z / l } : v; }
        float Smooth(float t) { t = (std::clamp)(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

        // 行ベクトル (v * M) の行列の掛け算
        void Multiply(const float a[16], const float b[16], float out[16]) {
            for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) s += a[r * 4 + k] * b[k * 4 + c];
                out[r * 4 + c] = s;
            }
        }

        D3D12_BLEND_DESC MakeBlend(D3D12_BLEND src, D3D12_BLEND dest, bool enable) {
            D3D12_BLEND_DESC blend{};
            D3D12_RENDER_TARGET_BLEND_DESC& rt = blend.RenderTarget[0];
            rt.BlendEnable = enable ? TRUE : FALSE;
            rt.SrcBlend = src;
            rt.DestBlend = dest;
            rt.BlendOp = D3D12_BLEND_OP_ADD;
            rt.SrcBlendAlpha = enable ? D3D12_BLEND_ZERO : D3D12_BLEND_ONE;     // 透明度は背景の 1 のまま
            rt.DestBlendAlpha = enable ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO;
            rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
            rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            return blend;
        }
    } // namespace

    // ============================================================
    // 用意
    // ============================================================
    bool LogoIntro3D::Load() {
        if (tried_) return ready_;
        tried_ = true;
        ready_ = LoadData() && CreatePipelines();
        return ready_;
    }

    bool LogoIntro3D::LoadData() {
        std::error_code ec;
        if (!std::filesystem::exists(kDataPath, ec)) return false;
        for (const auto& pair : kTexturePaths) for (const char* path : pair) if (!std::filesystem::exists(path, ec)) return false;

        std::ifstream file(kDataPath, std::ios::binary);
        if (!file.is_open()) return false;
        Header header{};
        file.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (!file || std::memcmp(header.magic, "EGLI", 4) != 0 || header.version != 1) return false;
        if (header.vertexCount == 0 || header.indexCount == 0 || header.particleCount == 0) return false;
        for (const auto& sub : header.submesh) if (sub[0] + sub[1] > header.indexCount) return false;

        const size_t vertexBytes = static_cast<size_t>(header.vertexCount) * kVertexFloats * sizeof(float);
        const size_t indexBytes = static_cast<size_t>(header.indexCount) * sizeof(uint32_t);
        const size_t particleBytes = static_cast<size_t>(header.particleCount) * kParticleFloats * sizeof(float);
        std::vector<uint8_t> data(vertexBytes + indexBytes + particleBytes);
        file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!file) return false;
        {
            const uint32_t* indices = reinterpret_cast<const uint32_t*>(data.data() + vertexBytes);
            for (uint32_t i = 0; i < header.indexCount; ++i) if (indices[i] >= header.vertexCount) return false;
        }

        auto* dx = DirectXCommon::GetInstance();
        auto upload = [&](Microsoft::WRL::ComPtr<ID3D12Resource>& resource, const uint8_t* source, size_t bytes, const wchar_t* name) {
            resource = dx->CreateBufferResource(bytes);
            resource->SetName(name);
            void* mapped = nullptr;
            resource->Map(0, nullptr, &mapped);
            std::memcpy(mapped, source, bytes);
            resource->Unmap(0, nullptr);
        };
        upload(vertexBuffer_, data.data(), vertexBytes, L"LogoIntroVertices");
        upload(indexBuffer_, data.data() + vertexBytes, indexBytes, L"LogoIntroIndices");
        upload(particleBuffer_, data.data() + vertexBytes + indexBytes, particleBytes, L"LogoIntroParticles");
        vbView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
        vbView_.SizeInBytes = static_cast<UINT>(vertexBytes);
        vbView_.StrideInBytes = kVertexFloats * sizeof(float);
        ibView_.BufferLocation = indexBuffer_->GetGPUVirtualAddress();
        ibView_.SizeInBytes = static_cast<UINT>(indexBytes);
        ibView_.Format = DXGI_FORMAT_R32_UINT;

        constantBuffer_ = dx->CreateBufferResource(kConstantStride * kSlotsPerFrame * kFrames);
        constantBuffer_->SetName(L"LogoIntroConstants");
        constantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&constantsMapped_));

        for (int part = 0; part < 2; ++part) for (int map = 0; map < 2; ++map) textures_[part][map] = TextureManager::LoadLinear(kTexturePaths[part][map]);

        vertexCount_ = header.vertexCount;
        indexCount_ = header.indexCount;
        particleCount_ = header.particleCount;
        std::memcpy(submesh_, header.submesh, sizeof(submesh_));
        floorY_ = header.floorY;
        return true;
    }

    bool LogoIntro3D::CreatePipelines() {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();

        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_ANISOTROPIC;
        sampler.MaxAnisotropy = 8;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderRegister = 0;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        RootSignatureBuilder builder;
        builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
            .AddCBV(0, D3D12_SHADER_VISIBILITY_ALL)                     // 0 b0 : 定数
            .AddSRV(0, D3D12_SHADER_VISIBILITY_VERTEX)                  // 1 t0 : 粒子
            .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, D3D12_SHADER_VISIBILITY_PIXEL)    // 2 t1 : 凹凸
            .AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, D3D12_SHADER_VISIBILITY_PIXEL)    // 3 t2 : 粗さ
            .AddStaticSampler(sampler);
        rootSignature_ = builder.Build(device, "LogoIntroRootSignature");
        if (!rootSignature_) return false;

        auto compile = [&](const wchar_t* path, const wchar_t* profile) { return dx->CompileShader(path, profile); };
        auto fullscreenVS = compile(L"EngineResources/Shaders/LogoIntroFullscreen.VS.hlsl", L"vs_6_0");
        auto backgroundPS = compile(L"EngineResources/Shaders/LogoIntroBackground.PS.hlsl", L"ps_6_0");
        auto floorVS = compile(L"EngineResources/Shaders/LogoIntroFloor.VS.hlsl", L"vs_6_0");
        auto floorPS = compile(L"EngineResources/Shaders/LogoIntroFloor.PS.hlsl", L"ps_6_0");
        auto meshVS = compile(L"EngineResources/Shaders/LogoIntroMesh.VS.hlsl", L"vs_6_0");
        auto meshPS = compile(L"EngineResources/Shaders/LogoIntroMesh.PS.hlsl", L"ps_6_0");
        auto particleVS = compile(L"EngineResources/Shaders/LogoIntroParticle.VS.hlsl", L"vs_6_0");
        auto particlePS = compile(L"EngineResources/Shaders/LogoIntroParticle.PS.hlsl", L"ps_6_0");
        if (!fullscreenVS || !backgroundPS || !floorVS || !floorPS || !meshVS || !meshPS || !particleVS || !particlePS) return false;

        auto makeDesc = [&](IDxcBlob* vs, IDxcBlob* ps) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = rootSignature_.Get();
            desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
            desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
            desc.BlendState = MakeBlend(D3D12_BLEND_ONE, D3D12_BLEND_ZERO, false);
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.RasterizerState.DepthClipEnable = TRUE;
            desc.DepthStencilState.DepthEnable = TRUE;
            desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
            desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
            desc.NumRenderTargets = 1;
            desc.RTVFormats[0] = PostProcess::kHDRFormat;
            desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.SampleDesc.Count = 1;
            desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
            return desc;
        };
        auto create = [&](const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc, Microsoft::WRL::ComPtr<ID3D12PipelineState>& pso) {
            return SUCCEEDED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso)));
        };

        // 背景 : 一番奥。奥行きは見ない・書かない
        D3D12_GRAPHICS_PIPELINE_STATE_DESC background = makeDesc(fullscreenVS.Get(), backgroundPS.Get());
        background.DepthStencilState.DepthEnable = FALSE;
        background.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        // 床 : 映り込みの上に半透明で重ねる
        D3D12_GRAPHICS_PIPELINE_STATE_DESC floorDesc = makeDesc(floorVS.Get(), floorPS.Get());
        floorDesc.BlendState = MakeBlend(D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, true);
        // ロゴ
        static const D3D12_INPUT_ELEMENT_DESC kLayout[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC mesh = makeDesc(meshVS.Get(), meshPS.Get());
        mesh.InputLayout = { kLayout, _countof(kLayout) };
        // 粒子 : 光を足す。奥行きは見るが書かない
        D3D12_GRAPHICS_PIPELINE_STATE_DESC particle = makeDesc(particleVS.Get(), particlePS.Get());
        particle.BlendState = MakeBlend(D3D12_BLEND_ONE, D3D12_BLEND_ONE, true);
        particle.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

        return create(background, backgroundPSO_) && create(floorDesc, floorPSO_) && create(mesh, meshPSO_) && create(particle, particlePSO_);
    }

    void LogoIntro3D::Finalize() {
        if (constantBuffer_ && constantsMapped_) constantBuffer_->Unmap(0, nullptr);
        constantsMapped_ = nullptr;
        backgroundPSO_.Reset(); floorPSO_.Reset(); meshPSO_.Reset(); particlePSO_.Reset();
        rootSignature_.Reset();
        vertexBuffer_.Reset(); indexBuffer_.Reset(); particleBuffer_.Reset(); constantBuffer_.Reset();
        ready_ = false;
        tried_ = false;     // テクスチャは共有なので解放しない
    }

    // ============================================================
    // 描画
    // ============================================================
    D3D12_GPU_VIRTUAL_ADDRESS LogoIntro3D::WriteConstants(int slot, const Constants& constants) {
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        const size_t index = static_cast<size_t>(frame % kFrames) * kSlotsPerFrame + static_cast<size_t>(slot);
        std::memcpy(constantsMapped_ + index * kConstantStride, &constants, sizeof(constants));
        return constantBuffer_->GetGPUVirtualAddress() + index * kConstantStride;
    }

    void LogoIntro3D::DrawLogo(D3D12_GPU_VIRTUAL_ADDRESS constants) {
        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        TextureManager* textures = TextureManager::GetInstance();
        cmd->SetPipelineState(meshPSO_.Get());
        cmd->SetGraphicsRootConstantBufferView(0, constants);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->IASetVertexBuffers(0, 1, &vbView_);
        cmd->IASetIndexBuffer(&ibView_);
        for (int part = 0; part < 2; ++part) {
            if (submesh_[part][1] == 0) continue;
            cmd->SetGraphicsRootDescriptorTable(2, textures->GetGPUSRVHandle(textures_[part][0]));
            cmd->SetGraphicsRootDescriptorTable(3, textures->GetGPUSRVHandle(textures_[part][1]));
            cmd->DrawIndexedInstanced(submesh_[part][1], 1, submesh_[part][0], 0, 0);
        }
    }

    void LogoIntro3D::DrawParticles(D3D12_GPU_VIRTUAL_ADDRESS constants) {
        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->SetPipelineState(particlePSO_.Get());
        cmd->SetGraphicsRootConstantBufferView(0, constants);
        cmd->SetGraphicsRootShaderResourceView(1, particleBuffer_->GetGPUVirtualAddress());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(6, particleCount_, 0, 0);
    }

    void LogoIntro3D::Render(float t) {
        if (!ready_) return;
        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();
        RenderTexture& scene = Renderer::GetInstance()->GetSceneTexture();
        const float width = static_cast<float>(scene.GetWidth()), height = static_cast<float>((std::max)(scene.GetHeight(), 1u));

        // ---- カメラ : ゆっくり寄りながら、少し右から正面へ回り込む ----
        const float move = Smooth(t / kHold);
        const Vec3 eye{ 1.6f * (1.0f - move), 3.25f - 0.15f * move, -24.5f + 2.6f * move };
        const Vec3 target{ 0.0f, 2.75f, 0.0f };
        const Vec3 zAxis = Normalize(Sub(target, eye));
        const Vec3 xAxis = Normalize(Cross(Vec3{ 0.0f, 1.0f, 0.0f }, zAxis));
        const Vec3 yAxis = Cross(zAxis, xAxis);
        const float view[16] = {
            xAxis.x, yAxis.x, zAxis.x, 0.0f,
            xAxis.y, yAxis.y, zAxis.y, 0.0f,
            xAxis.z, yAxis.z, zAxis.z, 0.0f,
            -Dot(xAxis, eye), -Dot(yAxis, eye), -Dot(zAxis, eye), 1.0f };
        constexpr float kFovY = 27.0f * 3.14159265f / 180.0f;
        constexpr float kNear = 0.1f, kFar = 200.0f;
        const float yScale = 1.0f / std::tan(kFovY * 0.5f);
        const float xScale = yScale / (width / height);
        const float projection[16] = {
            xScale, 0.0f, 0.0f, 0.0f,
            0.0f, yScale, 0.0f, 0.0f,
            0.0f, 0.0f, kFar / (kFar - kNear), 1.0f,
            0.0f, 0.0f, -kNear * kFar / (kFar - kNear), 0.0f };

        Constants c{};
        Multiply(view, projection, c.viewProjection);
        c.cameraPosition[0] = eye.x; c.cameraPosition[1] = eye.y; c.cameraPosition[2] = eye.z;
        c.time = t;
        c.screenSize[0] = width; c.screenSize[1] = height;
        c.floorY = floorY_;
        c.mirror = 0.0f;
        c.intensity = 1.0f;
        c.sweep = (std::clamp)((t - 3.9f) / 1.3f, 0.0f, 1.0f);
        c.fade = Smooth(t / 0.8f);
        c.focal = height * 0.5f * yScale;
        const D3D12_GPU_VIRTUAL_ADDRESS normal = WriteConstants(0, c);
        Constants m = c;
        m.mirror = 1.0f;
        m.intensity = 0.45f;
        const D3D12_GPU_VIRTUAL_ADDRESS mirrored = WriteConstants(1, m);

        // ---- HDR に描いて、光をにじませてから画面へ (PostProcess) ----
        ScenePostProcessData post;
        post.enabled = true;
        post.bloom = true;
        post.bloomIntensity = 0.7f;
        post.bloomThreshold = 0.9f;
        post.bloomSoftKnee = 0.6f;
        post.bloomScatter = 0.75f;
        post.contrast = 0.12f;
        post.vignetteIntensity = 0.4f;
        post.vignetteSmoothness = 0.6f;
        post.grain = 0.05f;
        SceneEnvironmentData environment;
        environment.exposure = 0.0f;
        environment.tonemap = "ACES";
        PostProcess::Get().BeginScene(post, environment);
        cmd->ClearDepthStencilView(dx->GetDSVHandle(), D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        ID3D12DescriptorHeap* heaps[] = { dx->GetSRVHeap() };
        cmd->SetDescriptorHeaps(1, heaps);
        cmd->SetGraphicsRootSignature(rootSignature_.Get());
        cmd->SetGraphicsRootShaderResourceView(1, particleBuffer_->GetGPUVirtualAddress());
        {
            TextureManager* textures = TextureManager::GetInstance();
            cmd->SetGraphicsRootDescriptorTable(2, textures->GetGPUSRVHandle(textures_[0][0]));
            cmd->SetGraphicsRootDescriptorTable(3, textures->GetGPUSRVHandle(textures_[0][1]));
        }

        // 背景
        cmd->SetPipelineState(backgroundPSO_.Get());
        cmd->SetGraphicsRootConstantBufferView(0, normal);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);
        // 床に映った姿 (床の下に折り返して描き、その上に半透明の床を重ねる)
        DrawLogo(mirrored);
        DrawParticles(mirrored);
        cmd->SetPipelineState(floorPSO_.Get());
        cmd->SetGraphicsRootConstantBufferView(0, normal);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(6, 1, 0, 0);
        // ロゴと粒子
        DrawLogo(normal);
        DrawParticles(normal);

        PostProcess::Get().EndScene();
    }

} // namespace EGGEngine
