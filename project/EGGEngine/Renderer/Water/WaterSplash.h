#pragma once
// ============================================================
// WaterSplash : 水しぶきの粒 (WaterVolume コンポーネント)
//
//   ・飛び込み (EmitImpact) : 物が水面を上から下へ通り抜けた瞬間に、物の大きさ (半径) と速さから決める
//       - 粒の数   : 半径 × 速さに比例 (大きく速いほど多い)
//       - 飛ぶ高さ : 上向きの初速 u = 速さ × 0.55 × (1 + 大きさの分)。高さは u² / 2g (5 m/秒で落とすと約 0.4 m)
//       - 広がり   : 物のふち (輪) から外へ飛ぶ (王冠)。外向きの速さも u に比例
//       - 水柱     : 速く (3 m/秒以上) 落ちた物は、真ん中から細い水柱 (Worthington jet) も上がる
//   ・歩いたとき (EmitWake) : 水面を横切って動いている物の前から、速さに合わせた数の小さなしぶき
//   ・粒は重力で落ち、水面より下に来たら消える。消えた所を onLand で知らせる (水面に小さな波紋を立てる)
//   ・粒は CPU で動かし (最大 kMaxDroplets 個)、毎フレーム GPU のバッファに書いて、1 回の DrawInstanced で描く
// ============================================================
#include <cstdint>
#include <functional>
#include <random>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    class Camera;

    // Splash.hlsli の SplashConstants と同じ並び
    struct SplashConstants {
        Vector4 color;
        float toSun[3]{ 0.0f, 1.0f, 0.0f };
        float sunIntensity = 0.0f;
        float sunColor[3]{ 1.0f, 1.0f, 1.0f };
        uint32_t dropletCount = 0;
    };
    static_assert(sizeof(SplashConstants) == 48, "SplashConstants は Splash.hlsli と同じ大きさにする");

    class WaterSplash {
    public:
        static constexpr uint32_t kMaxDroplets = 4096;

        // しぶきの見た目と強さ (WaterVolume の設定から)
        struct Style {
            uint64_t waterKey = 0;      // どの WaterVolume の粒か (色を分ける・落ちた所の波紋をその水に立てる)
            float surfaceY = 0.0f;      // 水面の高さ (これより下に来たら消える)
            float strength = 1.0f;      // 高さ・数の倍率
            float size = 0.035f;        // 粒の大きさ (m)
        };

        ~WaterSplash();

        // 飛び込み : point は水面の上の当たった所、radius は物の半径 (m)、velocity は物の速さ
        void EmitImpact(const Style& style, const Vector3& point, float radius, const Vector3& velocity);
        // 歩いたとき : dt の間に出す分 (速さと大きさで数が決まる)。front は進む向きの水面の上の所
        void EmitWake(const Style& style, const Vector3& front, float radius, const Vector3& velocity, float amount, float dt);
        // 粒を動かす。水面より下に来て消えた粒の所を onLand(waterKey, x, z, size) で知らせる
        void Update(float dt, const std::function<void(uint64_t, float, float, float)>& onLand);
        // フレームの描画の初めに呼ぶ (粒のバッファを先頭から使い直す)
        void BeginFrame() { written_ = 0; }
        // 水ごとの色で描く (その水の粒だけ)
        void Render(const Camera& camera, uint64_t waterKey, SplashConstants look);

        void Clear() { droplets_.clear(); wakeCarry_ = 0.0f; }
        size_t Count() const { return droplets_.size(); }

        // エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ。PSO などを消す
        static void FinalizeRenderer();

    private:
        struct Droplet {
            Vector3 position;
            Vector3 velocity;
            float size = 0.03f;
            float age = 0.0f;
            float life = 2.0f;
            float surfaceY = 0.0f;
            uint64_t waterKey = 0;
        };
        void Spawn(const Style& style, const Vector3& position, const Vector3& velocity, float size, float life);
        float Random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(random_); }

        std::vector<Droplet> droplets_;
        std::mt19937 random_{ 20261118u };
        float wakeCarry_ = 0.0f;                // 歩いたしぶきの、まだ出していない端数
        // 描く (粒のバッファ。水ごとに区切って書く)
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer_;
        uint8_t* mapped_ = nullptr;
        uint32_t written_ = 0;                  // このフレームにバッファへ書いた粒の数
    };

} // namespace EGGEngine
