#pragma once
// ============================================================
// 水面を描く (WaterVolume コンポーネント)
//
//   WaterRippleField : 歩いた跡の波。水面の高さを、マスの格子で計算する (波の方程式。CPU)
//     ・カメラ (または決めた物) のまわりだけ計算する。中心が動いたら、マスの単位で中身をずらす
//     ・動く物が水面を横切っている所を押し下げる → 輪になって広がり、動き続けると V 字の引き波になる
//     ・1 ステップで約 0.7 マス進むので、rippleSpeed (m/秒) から 1 秒のステップの数を決める。
//       ステップの間は、前と今の高さを両方送って、シェーダーでなめらかにつなぐ
//     ・高さは毎フレーム、アップロード用のバッファ (CPU から書ける) に書いて、シェーダーが直接読む
//   WaterRenderer : 水面の PSO と定数。頂点バッファは使わない (マスを SV_VertexID から作る)
//     ・シーンの奥行きを読む (水の厚さ) ため、描く間だけ奥行きバッファを「読むだけ」の状態にする
//     ・ポストプロセスの HDR に描いている間は HDR 用の PSO
// ============================================================
#include <cstdint>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    class Camera;

    // Water.hlsli の WaterConstants と同じ並び
    struct WaterConstants {
        float center[2]{};
        float surfaceY = 0.0f;
        float time = 0.0f;
        float halfSize[2]{ 10.0f, 10.0f };
        float gridResolution = 128.0f;
        float edgeFade = 1.0f;
        float waves[4][4]{};            // 向き x, 向き z, k, 高さ
        float wavesB[4][4]{};           // ω, Q
        float details[4][4]{};
        float detailsB[4][4]{};
        Vector4 shallowColor;
        Vector4 deepColor;
        Vector4 skyColor;
        Vector4 foamColor;
        float clarity = 2.5f;
        float roughness = 0.04f;
        float reflection = 1.0f;
        float detailStrength = 1.0f;
        float shoreFoam = 0.35f;
        float crestFoam = 0.3f;
        uint32_t flags = 0;
        float sunIntensity = 1.0f;
        float toSun[3]{ 0.0f, 1.0f, 0.0f };
        float projectionM22 = 1.0f;
        float sunColor[3]{ 1.0f, 1.0f, 1.0f };
        float projectionM32 = 0.0f;
        float rippleOrigin[2]{};
        float rippleCellSize = 0.125f;
        uint32_t rippleResolution = 0;
        float rippleBlend = 1.0f;
        float padding[3]{};
    };
    static_assert(sizeof(WaterConstants) == 448, "WaterConstants は Water.hlsli と同じ大きさにする");

    class WaterRippleField {
    public:
        // 水面を押す物 1 つ (このステップで)
        struct Disturbance {
            float x = 0.0f, z = 0.0f;   // ワールドの位置
            float radius = 0.3f;        // 押す範囲の半径 (m)
            float amount = 0.0f;        // 押す量 (m。下に押すほど大きい)
        };

        ~WaterRippleField();

        // 大きさを決める (変わったら作り直す)
        void Configure(int resolution, float area);
        // 時間を進める。focus のまわりを計算する。disturbances は、このフレームの間ずっと押す物
        void Update(float dt, float focusX, float focusZ, float speed, float decay, const std::vector<Disturbance>& disturbances);
        // 1 回だけ水面を押す (しぶきが落ちた所・物が飛び込んだ所)。次の Update で入る
        void AddImpulse(float x, float z, float radius, float amount);
        // 計算した高さを GPU に送る (描く前に)
        void Upload();

        D3D12_GPU_VIRTUAL_ADDRESS GetBufferAddress() const;
        int GetResolution() const { return resolution_; }
        float GetCellSize() const { return cellSize_; }
        float GetOriginX() const { return static_cast<float>(originCellX_) * cellSize_; }
        float GetOriginZ() const { return static_cast<float>(originCellZ_) * cellSize_; }
        float GetBlend() const { return blend_; }
        bool IsReady() const { return buffer_ != nullptr && mapped_ != nullptr; }

    private:
        void Step(float damping, const std::vector<Disturbance>& disturbances);
        void Push(const Disturbance& d);
        void Recenter(float focusX, float focusZ);

        int resolution_ = 0;
        float area_ = 0.0f;
        float cellSize_ = 0.125f;
        int originCellX_ = 0, originCellZ_ = 0;     // マス 0 のワールドのマスの番号
        bool placed_ = false;
        std::vector<float> previous_, current_, next_;
        std::vector<Disturbance> impulses_;         // AddImpulse で入れた、まだ入れていない物
        float accumulator_ = 0.0f;
        float blend_ = 1.0f;
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer_;
        float* mapped_ = nullptr;
    };

    class WaterRenderer {
    public:
        static WaterRenderer& Get();

        // 1 つの水面を描く。ripple は無ければ nullptr。Environment が準備できていないときは描かない
        void Render(const Camera& camera, WaterConstants constants, const WaterRippleField* ripple);

        // エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ
        void Finalize();

    private:
        WaterRenderer() = default;
        bool Create();
        void EnsureDepthView();

        static constexpr uint32_t kSlots = 16;
        static constexpr uint32_t kSlotSize = 512;      // WaterConstants (448) を 256 の倍数に

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> hdrPipeline_;
        Microsoft::WRL::ComPtr<ID3D12Resource> constants_;
        Microsoft::WRL::ComPtr<ID3D12Resource> emptyRipple_;     // 歩いた跡の波が無いとき用 (中身は 0)
        uint8_t* mapped_ = nullptr;
        uint32_t slot_ = 0;
        // シーンの奥行きの SRV (ウィンドウの大きさが変わって奥行きバッファが作り直されたら、同じ番号に作り直す)
        Microsoft::WRL::ComPtr<ID3D12Resource> depthResource_;
        uint32_t depthSrvIndex_ = UINT32_MAX;
        D3D12_CPU_DESCRIPTOR_HANDLE depthSrvCpu_{};
        D3D12_GPU_DESCRIPTOR_HANDLE depthSrv_{};
        bool failed_ = false;
    };

} // namespace EGGEngine
