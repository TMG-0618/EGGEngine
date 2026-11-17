#pragma once
// ============================================================
// RainRenderer : 雨粒を描く (Rain コンポーネント)
//
//   ・頂点バッファは使わない。雨粒 1 つ = 四角形 1 枚 (6 頂点)。DrawInstanced(6, 雨粒の数) の 1 回で全部描く
//   ・雨粒の位置は Rain.VS.hlsl が「雨粒の番号と時間」から決める (CPU で 1 粒ずつ動かさない。数千粒でも軽い)
//   ・落ちる向きに伸ばして、カメラの方を向く細い四角形にする (速く落ちる線に見える)
//   ・半透明 (アルファブレンド)。奥行きは見るが書かない (物の後ろの雨粒は隠れ、雨粒同士は隠し合わない)
//   ・ポストプロセスの HDR に描いている間 (PostProcess::IsHDRPass) は HDR 用の PSO で描く
//   SceneObjectManager::Draw が、不透明な物・パーティクルの後に呼ぶ
// ============================================================
#include <cstdint>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    class Camera;

    // Rain.hlsli の RainConstants と同じ並び
    struct RainConstants {
        Matrix4x4 viewProjection;
        Vector3 cameraPosition;
        float time = 0.0f;
        Vector3 center;
        float fallSpeed = 9.0f;
        Vector3 areaSize;
        float dropLength = 0.45f;
        Vector3 wind;
        float dropWidth = 0.012f;
        Vector4 color;
        uint32_t dropCount = 0;
        float nearFade = 0.6f;
        float brightness = 1.0f;
        float padding = 0.0f;
    };
    static_assert(sizeof(RainConstants) == 160, "RainConstants は Rain.hlsli と同じ大きさにする");

    class RainRenderer {
    public:
        static RainRenderer& Get();

        // 1 つの Rain の雨粒を描く (viewProjection・cameraPosition はここで camera から入れる)
        void Render(const Camera& camera, RainConstants constants);

        // エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ
        void Finalize();

    private:
        RainRenderer() = default;
        bool Create();

        static constexpr uint32_t kSlots = 16;          // 定数の置き場所の数 (1 フレームに描ける Rain の数。順番に使い回す)
        static constexpr uint32_t kSlotSize = 256;      // 定数バッファの並び (256 バイト単位)

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;      // シーンの画面 (sRGB)
        Microsoft::WRL::ComPtr<ID3D12PipelineState> hdrPipeline_;   // ポストプロセスの HDR
        Microsoft::WRL::ComPtr<ID3D12Resource> constants_;
        uint8_t* mapped_ = nullptr;
        uint32_t slot_ = 0;
        bool failed_ = false;
    };

} // namespace EGGEngine
