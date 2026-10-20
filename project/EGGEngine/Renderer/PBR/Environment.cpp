#include "EGGEngine/Renderer/PBR/Environment.h"

#include <Windows.h>
#include <objbase.h>
#include <algorithm>
#include <cassert>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <sstream>

#include "DirectXTex.h"
#include "d3dx12.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Renderer/PBR/PBRPipeline.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"
#include "EGGEngine/SceneData/SceneData.h"

namespace EGGEngine {

    namespace {
        constexpr int kCubeSize = 256;      // 映り込みのキューブマップの 1 辺 (粗さ 0 の段)
        constexpr int kMipCount = 6;        // 256, 128, 64, 32, 16, 8
        constexpr size_t kSkyboxStride = 256;   // 定数バッファは 256 バイト単位

        // スカイボックスの定数 (Skybox.PS.hlsl の SkyboxConstants)
        struct SkyboxConstants {
            Matrix4x4 inverseViewProjection;
            float blur = 0.0f;
            float padding[3] = {};
        };
        static_assert(sizeof(SkyboxConstants) <= kSkyboxStride, "SkyboxConstants が大きすぎる");

        std::wstring ToWide(const std::string& utf8) {
            if (utf8.empty()) return std::wstring();
            const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
            std::wstring wide(static_cast<size_t>(length), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), wide.data(), length);
            return wide;
        }

        std::string LowerExtension(const std::string& path) {
            std::string ext = std::filesystem::path(path).extension().string();
            for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return ext;
        }

        // パノラマ画像を浮動小数点の RGB で読む (別スレッドで呼ぶ。.png / .jpg は WIC を使うので COM の初期化が要る)
        bool LoadPanorama(const std::string& path, IBL::FloatImage& out, std::string& error) {
            const std::wstring wpath = ToWide(path);
            const std::string ext = LowerExtension(path);
            DirectX::ScratchImage image;
            HRESULT hr = E_FAIL;
            if (ext == ".hdr") {
                hr = DirectX::LoadFromHDRFile(wpath.c_str(), nullptr, image);
            } else if (ext == ".dds") {
                hr = DirectX::LoadFromDDSFile(wpath.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, image);
            } else {
                // 色の画像 (sRGB) として読む。浮動小数点に変換するときにリニアになる
                hr = DirectX::LoadFromWICFile(wpath.c_str(), DirectX::WIC_FLAGS_DEFAULT_SRGB, nullptr, image);
            }
            if (FAILED(hr) || image.GetImageCount() == 0) {
                error = "HDRI を読めません: " + path;
                return false;
            }
            const DirectX::Image* source = image.GetImage(0, 0, 0);
            DirectX::ScratchImage converted;
            const DirectX::Image* rgba = source;
            if (source->format != DXGI_FORMAT_R32G32B32A32_FLOAT) {
                hr = DirectX::IsCompressed(source->format)
                    ? DirectX::Decompress(*source, DXGI_FORMAT_R32G32B32A32_FLOAT, converted)
                    : DirectX::Convert(*source, DXGI_FORMAT_R32G32B32A32_FLOAT, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, converted);
                if (FAILED(hr)) {
                    error = "HDRI の形式に対応していません: " + path;
                    return false;
                }
                rgba = converted.GetImage(0, 0, 0);
            }
            out.Resize(static_cast<int>(rgba->width), static_cast<int>(rgba->height));
            for (int y = 0; y < out.height; ++y) {
                const float* row = reinterpret_cast<const float*>(rgba->pixels + static_cast<size_t>(y) * rgba->rowPitch);
                for (int x = 0; x < out.width; ++x) {
                    float* d = out.At(x, y);
                    d[0] = (std::max)(row[x * 4 + 0], 0.0f);
                    d[1] = (std::max)(row[x * 4 + 1], 0.0f);
                    d[2] = (std::max)(row[x * 4 + 2], 0.0f);
                }
            }
            return true;
        }

        void ToLinear(const Vector4& srgb, float out[3]) {
            out[0] = PBR::SrgbToLinear(srgb.x);
            out[1] = PBR::SrgbToLinear(srgb.y);
            out[2] = PBR::SrgbToLinear(srgb.z);
        }

        int TonemapIndex(const std::string& name) {
            if (name == "ACES") return 1;
            if (name == "Neutral") return 2;
            if (name == "Reinhard") return 3;
            return 0;
        }
    } // namespace

    Environment& Environment::Get() {
        static Environment instance;
        return instance;
    }

    // ============================================================
    // GPU の資源
    // ============================================================
    void Environment::EnsureInitialized() {
        if (initialized_) return;
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();
        HRESULT hr = S_OK;

        // [0] = 普通に描くとき (露出・トーンマップをシェーダで掛ける)、[1] = ポストプロセスの HDR に描くとき (掛けない。最後にまとめて掛ける)
        constantsResource_ = dx->CreateBufferResource(512);
        constantsResource_->SetName(L"EnvironmentConstants");
        constantsResource_->Map(0, nullptr, reinterpret_cast<void**>(&constants_));
        constants_[0] = PBR::EnvironmentConstants{};
        *reinterpret_cast<PBR::EnvironmentConstants*>(reinterpret_cast<uint8_t*>(constants_) + 256) = PBR::EnvironmentConstants{};

        skyboxResource_ = dx->CreateBufferResource(kSkyboxStride * kSkyboxBufferCount);
        skyboxResource_->SetName(L"SkyboxConstants");
        skyboxResource_->Map(0, nullptr, reinterpret_cast<void**>(&skyboxMapped_));

        // ---- 白 1x1 (使わないマップの代わり) ----
        {
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = 1;
            desc.Height = 1;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&white_.resource));
            assert(SUCCEEDED(hr));
            white_.resource->SetName(L"PBRWhiteTexture");
            static const uint8_t kWhite[4] = { 255, 255, 255, 255 };
            D3D12_SUBRESOURCE_DATA data{ kWhite, 4, 4 };
            auto upload = dx->CreateBufferResource(GetRequiredIntermediateSize(white_.resource.Get(), 0, 1));
            UpdateSubresources(dx->GetCommandList().Get(), white_.resource.Get(), upload.Get(), 0, 0, 1, &data);
            D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(white_.resource.Get(),
                D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            dx->GetCommandList()->ResourceBarrier(1, &barrier);
            pendingUploads_.push_back(upload);
            const SRVAllocation srv = dx->GetSRVManager().Allocate();
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Texture2D.MipLevels = 1;
            device->CreateShaderResourceView(white_.resource.Get(), &view, srv.cpuHandle);
            white_.srv = srv.gpuHandle;
            white_.srvIndex = srv.index;
        }

        // ---- 作る前の環境 (灰色 1x1) ----
        {
            const uint16_t gray = IBL::FloatToHalf(0.18f);
            const uint16_t one = IBL::FloatToHalf(1.0f);
            static uint16_t pixel[4];
            pixel[0] = gray; pixel[1] = gray; pixel[2] = gray; pixel[3] = one;
            std::vector<const uint16_t*> faces(6, pixel);
            cube_ = CreateCube(1, 1, faces);
        }
        ExecuteUpload();
        constants_->prefilterMipCount = 1.0f;
        initialized_ = true;
    }

    Environment::GpuTexture Environment::CreateCube(int size, int mipCount, const std::vector<const uint16_t*>& subresourceData) {
        auto* dx = DirectXCommon::GetInstance();
        ID3D12Device* device = dx->GetDevice().Get();
        GpuTexture texture;
        texture.mipCount = mipCount;

        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = static_cast<UINT64>(size);
        desc.Height = static_cast<UINT>(size);
        desc.DepthOrArraySize = 6;
        desc.MipLevels = static_cast<UINT16>(mipCount);
        desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count = 1;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture.resource));
        assert(SUCCEEDED(hr));
        (void)hr;
        texture.resource->SetName(L"EnvironmentCube");

        // サブリソースの番号 = ミップ + 面 × ミップ数
        const UINT count = static_cast<UINT>(6 * mipCount);
        std::vector<D3D12_SUBRESOURCE_DATA> subresources(count);
        for (int face = 0; face < 6; ++face) {
            for (int mip = 0; mip < mipCount; ++mip) {
                const int s = (std::max)(size >> mip, 1);
                D3D12_SUBRESOURCE_DATA& data = subresources[static_cast<size_t>(face * mipCount + mip)];
                data.pData = subresourceData[static_cast<size_t>(face * mipCount + mip)];
                data.RowPitch = static_cast<LONG_PTR>(s) * 8;
                data.SlicePitch = static_cast<LONG_PTR>(s) * s * 8;
            }
        }
        auto upload = dx->CreateBufferResource(GetRequiredIntermediateSize(texture.resource.Get(), 0, count));
        upload->SetName(L"EnvironmentCubeUpload");
        UpdateSubresources(dx->GetCommandList().Get(), texture.resource.Get(), upload.Get(), 0, 0, count, subresources.data());
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(texture.resource.Get(),
            D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        dx->GetCommandList()->ResourceBarrier(1, &barrier);
        pendingUploads_.push_back(upload);

        const SRVAllocation srv = dx->GetSRVManager().Allocate();
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        view.TextureCube.MostDetailedMip = 0;
        view.TextureCube.MipLevels = static_cast<UINT>(mipCount);
        view.TextureCube.ResourceMinLODClamp = 0.0f;
        device->CreateShaderResourceView(texture.resource.Get(), &view, srv.cpuHandle);
        texture.srv = srv.gpuHandle;
        texture.srvIndex = srv.index;
        return texture;
    }

    // 積んだ転送を GPU で実行し、終わるまで待つ (TextureManager と同じ。更新中 = 描画コマンドを積む前に呼ぶ)
    //   ※以前は自前のコマンドリストで転送していたが、GPU-based validation で「コピー先の状態のまま描画に使われた」と
    //     判定されることがあったため、エンジンのコマンドリストに統一した
    void Environment::ExecuteUpload() {
        DirectXCommon::GetInstance()->ExecuteCommandsImmediately();
        pendingUploads_.clear();
    }

    void Environment::ReleaseTexture(GpuTexture& texture) {
        if (texture.srvIndex != UINT32_MAX) DirectXCommon::GetInstance()->GetSRVManager().Free(texture.srvIndex);
        texture = GpuTexture{};
    }

    D3D12_GPU_VIRTUAL_ADDRESS Environment::GetConstantsAddress() const {
        if (!constantsResource_) return 0;
        return constantsResource_->GetGPUVirtualAddress() + (PostProcess::IsHDRPass() ? 256 : 0);
    }

    // ============================================================
    // 毎フレーム
    // ============================================================
    void Environment::Update(const SceneEnvironmentData& environment, const SceneLightingData& lighting) {
        EnsureInitialized();
        auto* dx = DirectXCommon::GetInstance();
        const uint64_t frame = dx->GetFrameCount();

        // 差し替えた古いキューブマップ : GPU が使い終わってから消す
        for (auto it = graves_.begin(); it != graves_.end();) {
            if (frame >= it->frame + 3) { ReleaseTexture(it->texture); it = graves_.erase(it); }
            else ++it;
        }

        // ---- 今の設定で、作り直しを頼む内容 ----
        BakeRequest request;
        std::ostringstream key;
        key.setf(std::ios::fixed);
        key.precision(3);
        if (environment.source == "HDRI" && !environment.hdri.empty()) {
            request.fromFile = true;
            request.path = environment.hdri;
            std::error_code ec;
            const auto stamp = std::filesystem::last_write_time(std::filesystem::path(ToWide(environment.hdri)), ec);
            key << "file|" << environment.hdri << '|' << (ec ? 0LL : static_cast<long long>(stamp.time_since_epoch().count()));
        } else {
            IBL::ProceduralSky& sky = request.sky;
            ToLinear(environment.skyZenith, sky.zenith);
            ToLinear(environment.skyHorizon, sky.horizon);
            ToLinear(environment.ground, sky.ground);
            sky.sun = environment.sunInSky && lighting.enabled && lighting.intensity > 0.0f;
            sky.sunSize = environment.sunSize;
            sky.sunIntensity = environment.sunIntensity * lighting.intensity;
            // 太陽は「光が来る向き」= 光の進む向きの反対
            Vector3 d = lighting.direction;
            const float length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (length > 0.001f) d = { -d.x / length, -d.y / length, -d.z / length };
            else d = { 0.0f, 1.0f, 0.0f };
            sky.sunDirection[0] = d.x; sky.sunDirection[1] = d.y; sky.sunDirection[2] = d.z;
            sky.sunColor[0] = lighting.color.x; sky.sunColor[1] = lighting.color.y; sky.sunColor[2] = lighting.color.z;
            key << "sky";
            for (float v : sky.zenith) key << '|' << v;
            for (float v : sky.horizon) key << '|' << v;
            for (float v : sky.ground) key << '|' << v;
            key << '|' << sky.sun;
            if (sky.sun) {
                key << '|' << sky.sunSize << '|' << sky.sunIntensity;
                for (float v : sky.sunDirection) key << '|' << v;
                for (float v : sky.sunColor) key << '|' << v;
            }
        }
        request.key = key.str();
        if (request.key != wantedKey_) {
            wantedKey_ = request.key;
            wantedRequest_ = request;
        }

        // ---- 出来上がっていれば差し替え、まだなら次を頼む ----
        // (計算中に設定が変わっても止めずに最後まで作り、終わってから最新の設定でもう一度作る。
        //  スライダーを動かしている間も、少し遅れて見た目が追いかけてくる)
        CollectBake();
        if (!baking_ && wantedKey_ != bakedKey_) StartBake(wantedRequest_);

        // ---- 定数 ----
        PBR::EnvironmentConstants& c = *constants_;
        for (int k = 0; k < 9; ++k) {
            c.sh[k][0] = sh_[k][0]; c.sh[k][1] = sh_[k][1]; c.sh[k][2] = sh_[k][2]; c.sh[k][3] = 0.0f;
        }
        c.diffuseIntensity = (std::max)(environment.diffuseIntensity, 0.0f);
        c.specularIntensity = (std::max)(environment.specularIntensity, 0.0f);
        c.prefilterMipCount = static_cast<float>(cube_.mipCount);
        c.exposure = std::exp2(environment.exposure);
        c.tonemap = TonemapIndex(environment.tonemap);
        const float radians = environment.rotation * 3.14159265f / 180.0f;
        c.rotationSin = std::sin(radians);
        c.rotationCos = std::cos(radians);
        c.skyboxIntensity = (std::max)(environment.skyboxIntensity, 0.0f);
        skyboxBlur_ = (std::clamp)(environment.skyboxBlur, 0.0f, 1.0f);
        // HDR 用 : 露出・トーンマップは最後 (PostProcess) で掛けるので、ここでは掛けない
        PBR::EnvironmentConstants& hdr = *reinterpret_cast<PBR::EnvironmentConstants*>(reinterpret_cast<uint8_t*>(constants_) + 256);
        hdr = c;
        hdr.exposure = 1.0f;
        hdr.tonemap = 0;
    }

    void Environment::StartBake(const BakeRequest& request) {
        bakingKey_ = request.key;
        baking_ = true;
        cancel_ = false;
        future_ = std::async(std::launch::async, &Environment::RunBake, request, &cancel_);
    }

    Environment::BakeOutput Environment::RunBake(BakeRequest request, const std::atomic<bool>* cancel) {
        BakeOutput output;
        output.key = request.key;
        const auto start = std::chrono::steady_clock::now();
        IBL::FloatImage panorama;
        if (request.fromFile) {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const bool loaded = LoadPanorama(request.path, panorama, output.error);
            if (SUCCEEDED(com)) CoUninitialize();
            if (!loaded) return output;
            IBL::ShrinkToWidth(panorama, 2048);     // 4K / 8K の HDRI でも、計算と転送を軽く
        } else {
            panorama = IBL::RenderProceduralSky(request.sky, 512, 256);
        }
        output.result = IBL::Bake(panorama, kCubeSize, kMipCount, cancel);
        output.seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        return output;
    }

    void Environment::CollectBake() {
        if (!baking_) return;
        if (future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        BakeOutput output = future_.get();
        baking_ = false;
        if (!output.error.empty()) {
            error_ = output.error;
            bakedKey_ = output.key;     // 同じ設定のまま何度も読み直さない (ファイルを直せば更新日時が変わって読み直す)
            std::printf("[Environment] %s\n", output.error.c_str());
            return;
        }
        const IBL::BakeResult& result = output.result;
        if (result.cancelled || result.levels.empty()) return;
        error_.clear();

        const int mipCount = static_cast<int>(result.levels.size());
        std::vector<const uint16_t*> subresources(static_cast<size_t>(6 * mipCount));
        for (int face = 0; face < 6; ++face) {
            for (int mip = 0; mip < mipCount; ++mip) {
                const IBL::BakeResult::Level& level = result.levels[static_cast<size_t>(mip)];
                subresources[static_cast<size_t>(face * mipCount + mip)] =
                    level.rgbaHalf.data() + static_cast<size_t>(face) * level.size * level.size * 4;
            }
        }
        GpuTexture cube = CreateCube(result.levels[0].size, mipCount, subresources);
        ExecuteUpload();
        graves_.push_back({ DirectXCommon::GetInstance()->GetFrameCount(), cube_ });
        cube_ = cube;
        std::memcpy(sh_, result.sh, sizeof(sh_));
        bakedKey_ = output.key;
        lastBakeSeconds_ = output.seconds;
    }

    // ============================================================
    // スカイボックス
    // ============================================================
    void Environment::DrawSkybox(const Camera& camera) {
        if (!initialized_) return;      // Update がまだ (環境を使う物が無い) なら描かない
        auto* dx = DirectXCommon::GetInstance();
        const uint64_t frame = dx->GetFrameCount();
        if (frame != skyboxFrame_) { skyboxFrame_ = frame; skyboxCursor_ = 0; }
        if (skyboxCursor_ >= kSkyboxBufferCount) return;    // 1 フレームに何度も描くことはまず無い

        SkyboxConstants constants;
        constants.inverseViewProjection = Matrix4x4::Inverse(camera.GetViewProjectionMatrix());
        constants.blur = skyboxBlur_ * static_cast<float>(cube_.mipCount - 1);
        const size_t offset = static_cast<size_t>(skyboxCursor_++) * kSkyboxStride;
        std::memcpy(skyboxMapped_ + offset, &constants, sizeof(constants));

        auto cmd = dx->GetCommandList();
        cmd->SetGraphicsRootSignature(PBRPipeline::GetSkyboxRootSignature());
        cmd->SetPipelineState(PBRPipeline::GetSkyboxPipelineState(PostProcess::IsHDRPass()));
        cmd->SetGraphicsRootConstantBufferView(0, skyboxResource_->GetGPUVirtualAddress() + offset);
        cmd->SetGraphicsRootConstantBufferView(1, GetConstantsAddress());
        cmd->SetGraphicsRootDescriptorTable(2, cube_.srv);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);

        // 元に戻す (この後の描画には、Object3D のルートシグネチャ・PSO が設定済みの前提のものがある)
        cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
        cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
    }

    // ============================================================
    // 終了
    // ============================================================
    void Environment::Finalize() {
        if (baking_) {
            cancel_ = true;
            future_.wait();
            baking_ = false;
        }
        if (!initialized_) return;
        for (Grave& grave : graves_) ReleaseTexture(grave.texture);
        graves_.clear();
        ReleaseTexture(cube_);
        ReleaseTexture(white_);
        if (constantsResource_) constantsResource_->Unmap(0, nullptr);
        if (skyboxResource_) skyboxResource_->Unmap(0, nullptr);
        constantsResource_.Reset();
        skyboxResource_.Reset();
        constants_ = nullptr;
        skyboxMapped_ = nullptr;
        pendingUploads_.clear();
        wantedKey_.clear();
        bakingKey_.clear();
        bakedKey_.clear();
        std::memset(sh_, 0, sizeof(sh_));
        initialized_ = false;
    }

} // namespace EGGEngine
