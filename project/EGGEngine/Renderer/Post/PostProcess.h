#pragma once
// ============================================================
// PostProcess : HDR の描画先 + ブルーム + 色の調整 (カラーグレーディング)
//
//   SceneObjectManager::Draw の中で、シーンに置いた 3D の物を描く間だけ使う:
//     BeginScene : 描画先を HDR (RGBA16F。1 を超える明るさを残せる) の画像に切り替える (奥行きはシーンのものを共有)
//     … 3D の物を描く (Model / スカイボックスは IsHDRPass() を見て、HDR 用の PSO で描く) …
//     EndScene   : ブルーム (明るい所を縮めてぼかして足す) → 露出・色の調整・トーンマップ → シーンの画面へ。描画先を戻す
//   何も描かなかった所は元の画面 (3D の前に描かれた物・クリア色) のまま。UI など、この後に描く物には掛からない
//
//   シーンの postProcess (ScenePostProcessData) が有効なときだけ使う (無効なら今までと全く同じ描き方)
// ============================================================
#include <cstdint>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

namespace EGGEngine {

    struct ScenePostProcessData;
    struct SceneEnvironmentData;

    class PostProcess {
    public:
        // シェーダの PostConstants (PostProcess.hlsli) と 1:1
        struct Constants {
            float texelSize[2] = { 0.0f, 0.0f };
            float exposure = 1.0f;
            float bloomThreshold = 1.0f;
            float bloomKnee = 0.5f;
            float bloomIntensity = 0.5f;
            float bloomScatter = 0.7f;
            int32_t tonemap = 0;
            float bloomTint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
            float whiteBalance[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
            float colorFilter[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
            float lift[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            float gamma[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
            float gain[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
            float contrast = 0.0f;
            float saturation = 0.0f;
            float vignetteIntensity = 0.0f;
            float vignetteSmoothness = 0.5f;
            float grain = 0.0f;
            float time = 0.0f;
            float aspect = 1.0f;
            int32_t bloomEnabled = 1;
        };
        static_assert(sizeof(Constants) == 160, "PostProcess.hlsli の PostConstants と大きさを合わせること");

        static PostProcess& Get();

        /// <summary>今、3D の物を HDR に描いている途中か (Model・スカイボックスが PSO を選ぶのに使う)</summary>
        static bool IsHDRPass() { return hdrPass_; }
        /// <summary>HDR の描画先の形式</summary>
        static constexpr DXGI_FORMAT kHDRFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

        /// <summary>描画先を HDR に切り替える (描画中、シーンの画面に描いているときに呼ぶ)</summary>
        void BeginScene(const ScenePostProcessData& settings, const SceneEnvironmentData& environment);
        /// <summary>ブルーム・色の調整をしてシーンの画面へ書き、描画先を戻す</summary>
        void EndScene();

        /// <summary>エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ</summary>
        void Finalize();

    private:
        PostProcess() = default;

        struct Target {
            Microsoft::WRL::ComPtr<ID3D12Resource> resource;
            D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
            D3D12_GPU_DESCRIPTOR_HANDLE srv{};
            uint32_t srvIndex = UINT32_MAX;
            uint32_t width = 0, height = 0;
            bool isRenderTarget = false;    // 今の状態 (false = シェーダから読む状態)
        };
        struct Grave {
            uint64_t frame;
            Target target;
        };
        enum class Pass { Prefilter, Downsample, Upsample, Resolve, Count };

        void EnsureTargets(uint32_t width, uint32_t height);
        void CreateTarget(Target& target, uint32_t width, uint32_t height, UINT rtvIndex, const wchar_t* name);
        void ReleaseTarget(Target& target);
        void ToRenderTarget(Target& target);
        void ToShaderResource(Target& target);
        D3D12_GPU_VIRTUAL_ADDRESS PushConstants(float texelWidth, float texelHeight);
        void DrawPass(Pass pass, D3D12_CPU_DESCRIPTOR_HANDLE rtv, uint32_t width, uint32_t height,
            D3D12_GPU_VIRTUAL_ADDRESS constants, D3D12_GPU_DESCRIPTOR_HANDLE source, D3D12_GPU_DESCRIPTOR_HANDLE source2);
        ID3D12RootSignature* GetRootSignature();
        ID3D12PipelineState* GetPipelineState(Pass pass);

        static bool hdrPass_;

        static constexpr int kMaxBloomLevels = 6;
        Target hdr_;                        // 3D の物を描く HDR の画面
        Target bloom_[kMaxBloomLevels];     // ブルーム (半分、1/4、1/8 …)
        int bloomLevels_ = 0;
        std::vector<Grave> graves_;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_;     // 自前の RTV (エンジンの RTV ヒープは 8 個しか無いので別に持つ)
        UINT rtvDescriptorSize_ = 0;

        Constants base_;                    // このフレームの設定 (段ごとに texelSize だけ変えて使う)
        bool active_ = false;               // BeginScene 〜 EndScene の間

        static constexpr int kConstantSlots = 32;     // 1 フレームの段の数 (縮小 + 拡大 + 仕上げ) より多く
        static constexpr size_t kConstantStride = 256;
        Microsoft::WRL::ComPtr<ID3D12Resource> constantsResource_;
        uint8_t* constantsMapped_ = nullptr;
        int constantCursor_ = 0;
        uint64_t constantFrame_ = UINT64_MAX;

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineStates_[static_cast<int>(Pass::Count)];
    };

} // namespace EGGEngine
