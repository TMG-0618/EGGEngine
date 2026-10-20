#pragma once
// ============================================================
// Environment : 環境 (IBL)・スカイボックス・画作り (露出・トーンマップ) の GPU 側
//
//   ・SceneData の environment (SceneEnvironmentData) から、映り込み用のキューブマップと環境光 (SH) を作る
//     (計算は EnvironmentBaker が別スレッドで行う。設定を変えている間も止まらない。出来上がったら差し替える)
//   ・PBR のマテリアルを描くとき (Model::DrawPBR) に、ここのキューブマップと定数バッファを使う
//   ・背景を "Skybox" にすると、DrawSkybox で環境をそのまま画面の奥に描く
//
//   SceneObjectManager が毎フレーム (更新中に) Update を呼ぶ。GPU への転送は TextureManager と同じく
//   エンジンのコマンドリストで即時実行するので、Update は描画コマンドを積む前に呼ぶこと
// ============================================================
#include <atomic>
#include <cstdint>
#include <future>
#include <string>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Renderer/PBR/EnvironmentBaker.h"
#include "EGGEngine/Renderer/PBR/PBRTypes.h"

namespace EGGEngine {

    struct SceneEnvironmentData;
    struct SceneLightingData;
    class Camera;

    class Environment {
    public:
        static Environment& Get();

        /// <summary>設定を反映する (変わっていれば作り直しを始める)。更新中 (描画コマンドを積む前) に呼ぶ</summary>
        void Update(const SceneEnvironmentData& environment, const SceneLightingData& lighting);

        /// <summary>背景に環境を描く (画面の奥 = まだ何も描かれていない所にだけ出る)。描画中に呼ぶ</summary>
        void DrawSkybox(const Camera& camera);

        /// <summary>GPU の資源ができているか (Update を一度でも呼んだか)。まだなら PBR の物は今まで通りの描き方になる</summary>
        bool IsReady() const { return initialized_; }

        // ---- PBR の描画で使う (IsReady のときだけ) ----
        D3D12_GPU_VIRTUAL_ADDRESS GetConstantsAddress() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetEnvironmentMap() const { return cube_.srv; }
        /// <summary>白 1x1 のテクスチャ (使わないマップの代わり)</summary>
        D3D12_GPU_DESCRIPTOR_HANDLE GetWhiteTexture() const { return white_.srv; }

        // ---- エディタ向け ----
        bool IsBaking() const { return baking_; }
        /// <summary>直近のエラー (HDRI が読めない等)。無ければ空</summary>
        const std::string& GetError() const { return error_; }
        /// <summary>最後に作り終えたときの、作るのにかかった時間 (秒)</summary>
        float GetLastBakeSeconds() const { return lastBakeSeconds_; }

        /// <summary>エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ</summary>
        void Finalize();

    private:
        Environment() = default;

        struct GpuTexture {
            Microsoft::WRL::ComPtr<ID3D12Resource> resource;
            D3D12_GPU_DESCRIPTOR_HANDLE srv{};
            uint32_t srvIndex = UINT32_MAX;
            int mipCount = 1;
        };
        // 作り直しを頼むときの中身 (別スレッドに渡すので、全部値で持つ)
        struct BakeRequest {
            std::string key;
            bool fromFile = false;
            std::string path;
            IBL::ProceduralSky sky;
        };
        struct BakeOutput {
            std::string key;
            IBL::BakeResult result;
            std::string error;
            float seconds = 0.0f;
        };
        struct Grave {
            uint64_t frame;
            GpuTexture texture;
        };

        /// <summary>GPU の資源を用意する (更新中に呼ぶ)</summary>
        void EnsureInitialized();
        static BakeOutput RunBake(BakeRequest request, const std::atomic<bool>* cancel);
        void StartBake(const BakeRequest& request);
        void CollectBake();
        GpuTexture CreateCube(int size, int mipCount, const std::vector<const uint16_t*>& faceData);
        void ExecuteUpload();
        void ReleaseTexture(GpuTexture& texture);

        bool initialized_ = false;

        std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> pendingUploads_;   // 転送が終わるまで持っておく中間バッファ

        GpuTexture cube_;           // 映り込みのキューブマップ (作る前は灰色 1x1)
        GpuTexture white_;          // 白 1x1
        std::vector<Grave> graves_; // 差し替えた古いキューブマップ (GPU が使い終わるまで待ってから消す)

        // ---- 定数バッファ ----
        Microsoft::WRL::ComPtr<ID3D12Resource> constantsResource_;
        PBR::EnvironmentConstants* constants_ = nullptr;
        float sh_[9][3] = {};
        float skyboxBlur_ = 0.0f;

        static constexpr int kSkyboxBufferCount = 8;    // 1 フレームにスカイボックスを描ける回数
        Microsoft::WRL::ComPtr<ID3D12Resource> skyboxResource_;
        uint8_t* skyboxMapped_ = nullptr;
        int skyboxCursor_ = 0;
        uint64_t skyboxFrame_ = UINT64_MAX;

        // ---- 作り直し (別スレッド) ----
        std::future<BakeOutput> future_;
        std::atomic<bool> cancel_{ false };
        bool baking_ = false;
        std::string wantedKey_;     // 今の設定
        std::string bakingKey_;     // 計算中の設定
        std::string bakedKey_;      // 今 GPU にある設定
        BakeRequest wantedRequest_;
        std::string error_;
        float lastBakeSeconds_ = 0.0f;
    };

} // namespace EGGEngine
