#pragma once
// ============================================================
// ShadowMap : 平行光源の影 (シャドウマップ)
//
//   1. 光から見た奥行きを描く (影を落とす物だけ。BeginCasterPass 〜 EndCasterPass の間に Model::DrawShadowCaster)
//   2. 普通に描くときに、そのピクセルが光から見て隠れているかを調べて暗くする
//      (PBR の物 : PBR.PS.hlsl、今まで通りの物 : Object3dShadow.PS.hlsl)
//
//   影が出るのは、カメラの前方 distance までの範囲 (その中心から離れるほど影が薄れて消える)。
//   カメラが動いても影がちらつかないよう、範囲はシャドウマップの 1 ピクセル単位でずらす。
//
//   SceneObjectManager が、更新中に Update、描画の最初に影を落とす物を描く (シーンの shadows の設定)
//
//   ポイントライト・スポットライトの影 (ライトの shadows をオンにした物。それぞれ最大 kMaxLocalShadows 個):
//     スポットライト : 光の位置から向きへの透視投影で描く (2D の配列。配列の番号 = Light のスポットライトの番号)
//     ポイントライト : 光の位置から 6 方向 (キューブ) に描く (キューブの配列。番号 = Light のポイントライトの番号)
//     BeginLocalPasses → BeginSpotPass / BeginPointFacePass ごとに影を落とす物を描く → EndLocalPasses
// ============================================================
#include <cstdint>
#include <vector>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

    struct SceneShadowData;
    class Camera;

    class ShadowMap {
    public:
        // シェーダの ShadowConstants (ShadowCommon.hlsli) と 1:1
        struct Constants {
            Matrix4x4 lightViewProjection = Matrix4x4::MakeIdentity();
            float texelSize = 1.0f;
            float depthBias = 0.0f;
            float normalBias = 0.0f;
            float strength = 1.0f;
            float softness = 1.0f;
            int32_t enabled = 0;
            float radius = 1.0f;
            float padding = 0.0f;
            Vector3 center = { 0.0f, 0.0f, 0.0f };
            float padding2 = 0.0f;
        };
        static_assert(sizeof(Constants) == 112, "ShadowCommon.hlsli の ShadowConstants と大きさを合わせること");

        static constexpr int kMaxLocalShadows = 4;
        // シェーダの LocalShadowConstants (ShadowCommon.hlsli) と 1:1
        struct LocalConstants {
            Matrix4x4 spotViewProjection[kMaxLocalShadows];
            float spotParams[kMaxLocalShadows][4] = {};     // x : 影あり, y : 奥行きのずらし, z : 距離 1 での 1 ピクセルの大きさ
            float pointParams[kMaxLocalShadows][4] = {};    // x : 影あり, y : near, z : far, w : 奥行きのずらし
            float settings[4] = {};                         // x : 面の向きへのずらし, y : ぼかし, z : 濃さ, w : ポイントの 1 ピクセルの大きさ
        };
        static_assert(sizeof(LocalConstants) == 400, "ShadowCommon.hlsli の LocalShadowConstants と大きさを合わせること");

        static ShadowMap& Get();

        /// <summary>
        /// 設定を反映する (解像度が変わったら作り直す)。更新中に呼ぶ。影がオフでも、PBR が使うので最小の資源は作る。
        /// spotWanted / pointWanted : 影を落とすスポットライト / ポイントライトがあるか (無ければ 1x1 の最小のものにする)
        /// </summary>
        void Update(const SceneShadowData& settings, bool spotWanted = false, bool pointWanted = false);
        bool IsReady() const { return texture_.resource != nullptr && spotMaps_.resource != nullptr && pointMaps_.resource != nullptr; }
        /// <summary>影が有効 (シーンの Shadows の Enable。影を受ける物は影を読む描き方になる)</summary>
        bool IsEnabled() const { return IsReady() && enabled_; }
        /// <summary>平行光源の影を描くか</summary>
        bool IsDirectionalEnabled() const { return IsEnabled() && directional_; }

        // ---- ポイントライト・スポットライトの影 (描画中) ----
        /// <summary>影を落とすスポットライト / ポイントライトのシャドウマップを描き始める</summary>
        void BeginLocalPasses();
        /// <summary>スポットライト index の影を描き始める。戻り値 = Model::DrawShadowCaster に渡す変換 (失敗なら 0)</summary>
        D3D12_GPU_VIRTUAL_ADDRESS BeginSpotPass(int index, const Vector3& position, const Vector3& direction, float angleDegrees, float range);
        /// <summary>ポイントライト index のキューブの面 face (0〜5 : +X, -X, +Y, -Y, +Z, -Z) を描き始める</summary>
        D3D12_GPU_VIRTUAL_ADDRESS BeginPointFacePass(int index, int face, const Vector3& position, float range);
        /// <summary>描き終わり。描画先をシーンの画面に戻す</summary>
        void EndLocalPasses();
        D3D12_GPU_DESCRIPTOR_HANDLE GetSpotShadowSRV() const { return spotMaps_.srv; }
        D3D12_GPU_DESCRIPTOR_HANDLE GetPointShadowSRV() const { return pointMaps_.srv; }
        D3D12_GPU_VIRTUAL_ADDRESS GetLocalConstantsAddress() const;

        /// <summary>
        /// 影を落とす物を描き始める (描画先をシャドウマップに切り替える)。描画中に呼ぶ。
        /// camera : 影を出す範囲の中心を決める。lightDirection : 光が進む向き。影が無効なら false (何もしない)
        /// </summary>
        bool BeginCasterPass(const Camera& camera, const Vector3& lightDirection);
        /// <summary>BeginCasterPass 〜 EndCasterPass の間の Model::DrawShadowCaster に渡す (光から見た画面への変換)</summary>
        D3D12_GPU_VIRTUAL_ADDRESS GetLightViewProjectionAddress() const;
        /// <summary>最後の BeginCasterPass の、光から見た画面への変換 (影の範囲の外の物を描かない判定に使う)</summary>
        const Matrix4x4& GetLightViewProjection() const { return lightViewProjection_; }
        /// <summary>描き終わり。描画先をシーンの画面 (Renderer のシーンテクスチャ) に戻す</summary>
        void EndCasterPass();

        // ---- 影を読む描画で使う ----
        D3D12_GPU_DESCRIPTOR_HANDLE GetShadowMapSRV() const { return texture_.srv; }
        D3D12_GPU_VIRTUAL_ADDRESS GetConstantsAddress() const;

        // ---- パイプライン (初回に作る) ----
        ID3D12RootSignature* GetCasterRootSignature();
        ID3D12PipelineState* GetCasterPipelineState();
        /// <summary>
        /// 今まで通りのモデルが影を受けて描くとき (Object3D の並び + 6 : t1 シャドウマップ + 7 : b3 影
        ///   + 8 : t2 スポットライトの影 + 9 : t3 ポイントライトの影 + 10 : b4 ポイント / スポットの影の設定)
        /// </summary>
        ID3D12RootSignature* GetReceiverRootSignature();
        /// <summary>影の比較用サンプラー (範囲の外は「光が届く」)</summary>
        static D3D12_STATIC_SAMPLER_DESC MakeComparisonSampler(UINT shaderRegister);

        /// <summary>エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ</summary>
        void Finalize();

    private:
        ShadowMap() = default;

        struct Texture {
            Microsoft::WRL::ComPtr<ID3D12Resource> resource;
            D3D12_GPU_DESCRIPTOR_HANDLE srv{};
            uint32_t srvIndex = UINT32_MAX;
            int size = 0;
            bool inDepthWrite = false;      // 今の状態 (false = シェーダから読む状態)
        };
        struct Grave {
            uint64_t frame;
            Texture texture;
        };

        void CreateTexture(int size);
        // スポット (2D の配列、slices 枚) / ポイント (キューブの配列、cube = true) のシャドウマップ。DSV は dsvBase 番から 1 枚ずつ
        void CreateArrayTexture(Texture& texture, int size, int slices, bool cube, int dsvBase, const wchar_t* name);
        void ReleaseTexture(Texture& texture);
        void ToDepthWrite(Texture& texture);
        void ToShaderResource(Texture& texture);
        D3D12_CPU_DESCRIPTOR_HANDLE DsvHandle(int index) const;
        // 1 つの面を描き始める (クリア・描画先・ビューポート・パイプライン)
        void BeginDepthPass(D3D12_CPU_DESCRIPTOR_HANDLE dsv, int size);
        D3D12_GPU_VIRTUAL_ADDRESS PushPassViewProjection(const Matrix4x4& viewProjection);
        Constants& CurrentConstants();

        Texture texture_;                   // 平行光源
        Texture spotMaps_;                  // スポットライト (2D の配列、kMaxLocalShadows 枚)
        Texture pointMaps_;                 // ポイントライト (キューブの配列、kMaxLocalShadows 個 = 6 × kMaxLocalShadows 枚)
        std::vector<Grave> graves_;
        bool enabled_ = false;
        bool directional_ = true;
        float localDepthBias_ = 0.0005f;
        float localNormalBias_ = 1.5f;
        static constexpr int kDsvDirectional = 0;
        static constexpr int kDsvSpot = 1;                                  // 1〜4
        static constexpr int kDsvPoint = 1 + kMaxLocalShadows;              // 5〜28
        static constexpr int kDsvCount = 1 + kMaxLocalShadows * 7;
        UINT dsvDescriptorSize_ = 0;
        float distance_ = 30.0f;
        Matrix4x4 lightViewProjection_ = Matrix4x4::MakeIdentity();   // 最後の BeginCasterPass の値 (CPU 用)
        float strength_ = 1.0f;
        float softness_ = 1.5f;
        float depthBias_ = 0.0015f;
        float normalBias_ = 1.5f;

        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvHeap_;  // シャドウマップ用 (エンジンの DSV ヒープは 1 つしか無いので別に持つ)

        // ポイント / スポットの影の設定 (1 フレーム 1 つ) と、面ごとの変換 (1 フレームに最大 kPassSlots 面)
        Microsoft::WRL::ComPtr<ID3D12Resource> localConstantsResource_;
        LocalConstants* localConstants_ = nullptr;
        static constexpr int kPassSlots = 64;
        Microsoft::WRL::ComPtr<ID3D12Resource> passResource_;
        uint8_t* passMapped_ = nullptr;
        int passCursor_ = 0;
        uint64_t passFrame_ = UINT64_MAX;

        // 定数 : 1 フレームに何回か影を描いてもいいように、いくつか持つ
        static constexpr int kSlotCount = 4;
        static constexpr size_t kSlotStride = 256;
        Microsoft::WRL::ComPtr<ID3D12Resource> constantsResource_;
        uint8_t* constantsMapped_ = nullptr;
        int slot_ = 0;
        uint64_t slotFrame_ = UINT64_MAX;
        bool passUsedSlot_ = false;         // このフレームで、もう影を描いたか (2 回目からは次の場所を使う)

        Microsoft::WRL::ComPtr<ID3D12RootSignature> casterRootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> casterPipelineState_;
        Microsoft::WRL::ComPtr<ID3D12RootSignature> receiverRootSignature_;
    };

} // namespace EGGEngine
