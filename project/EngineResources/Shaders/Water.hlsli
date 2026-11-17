// ============================================================
// Water : 水面 (WaterVolume コンポーネント。WaterRenderer)
//   C++ の WaterConstants (WaterRenderer.h) と同じ並び
//
//   ・頂点バッファは使わない。水面のマス (gridResolution × gridResolution) を SV_VertexID から作る
//   ・うねり : Gerstner 波を 4 つ重ねて、頂点を動かす (山がとがり、谷が広い本物らしい波の形)
//   ・さざ波 : もっと短い波を 4 つ、ピクセルごとに法線だけに足す (頂点の細かさに関係なく細かい)
//   ・歩いた跡の波 : CPU で計算した高さ (gRipple。前のステップと今のステップ) を、間を取って足す
//   ・水の厚さ : シーンの奥行き (gSceneDepth) と水面の奥行きの差。浅い所は底が透け、深い所は deepColor
// ============================================================
#ifndef WATER_HLSLI
#define WATER_HLSLI

#include "CameraOcclusion.hlsli"
#include "PBRCommon.hlsli"
#include "Weather.hlsli"

struct WaterConstants
{
    float32_t2 center;              // 箱の真ん中 (ワールドの XZ)
    float32_t surfaceY;             // 水面の高さ (ワールド)
    float32_t time;                 // 秒
    float32_t2 halfSize;            // 箱の大きさの半分 (XZ)
    float32_t gridResolution;       // 水面のマスの数 (1 辺)
    float32_t edgeFade;             // 箱のふちから、これだけでうねりを 0 にする
    float32_t4 waves[4];            // うねり (向き x, 向き z, 波数 k = 2π/波長, 高さ)
    float32_t4 wavesB[4];           // うねり (角速度 ω, とがり Q, 0, 0)
    float32_t4 details[4];          // さざ波 (向き x, 向き z, k, 高さ)
    float32_t4 detailsB[4];         // さざ波 (ω, 0, 0, 0)
    float32_t4 shallowColor;
    float32_t4 deepColor;
    float32_t4 skyColor;
    float32_t4 foamColor;
    float32_t clarity;              // この深さでほとんど底が見えなくなる (m)
    float32_t roughness;
    float32_t reflection;
    float32_t detailStrength;
    float32_t shoreFoam;            // 岸の泡の幅 (水の厚さ m)
    float32_t crestFoam;            // 波の山の泡
    uint32_t flags;                 // 1 = シーンの奥行きを読む、2 = 歩いた跡の波がある
    float32_t sunIntensity;
    float32_t3 toSun;               // 水面から太陽への向き
    float32_t projectionM22;        // プロジェクション行列の [2][2] と [3][2] (奥行き → カメラからの距離)
    float32_t3 sunColor;
    float32_t projectionM32;
    float32_t2 rippleOrigin;        // 歩いた跡の波のマス 0 の角 (ワールドの XZ)
    float32_t rippleCellSize;
    uint32_t rippleResolution;
    float32_t rippleBlend;          // 前のステップ → 今のステップ (0〜1)
    float32_t3 waterPadding;
};

static const uint32_t kWaterUseDepth = 1u;
static const uint32_t kWaterUseRipples = 2u;

ConstantBuffer<WaterConstants> gWater : register(b0);
ConstantBuffer<Camera> gCamera : register(b1);
StructuredBuffer<float32_t2> gRipple : register(t0);    // (前のステップ, 今のステップ) の高さ

struct WaterVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t3 worldPosition : POSITION0;   // 波で動かした後
    float32_t2 baseXZ : TEXCOORD0;          // 波で動かす前 (波の式の場所)
    float32_t crest : TEXCOORD1;            // 波の山の度合い (泡)
};

// 箱のふちで、うねりを 0 にする量 (1 = そのまま)
float WaterEdgeFade(float32_t2 xz)
{
    if (gWater.edgeFade <= 0.0f)
    {
        return 1.0f;
    }
    float32_t2 distance = gWater.halfSize - abs(xz - gWater.center);
    return saturate(min(distance.x, distance.y) / gWater.edgeFade);
}

// 歩いた跡の波の高さ (マスの間はなめらかにつなぐ。範囲の外は 0)
float WaterRippleHeight(float32_t2 xz)
{
    if ((gWater.flags & kWaterUseRipples) == 0u)
    {
        return 0.0f;
    }
    float32_t2 g = (xz - gWater.rippleOrigin) / gWater.rippleCellSize - 0.5f;
    float32_t2 i0 = floor(g);
    float32_t2 f = g - i0;
    int n = (int)gWater.rippleResolution;
    int2 c = int2(i0);
    if (c.x < 0 || c.y < 0 || c.x + 1 >= n || c.y + 1 >= n)
    {
        return 0.0f;
    }
    float32_t2 a = gRipple[c.y * n + c.x];
    float32_t2 b = gRipple[c.y * n + c.x + 1];
    float32_t2 d = gRipple[(c.y + 1) * n + c.x];
    float32_t2 e = gRipple[(c.y + 1) * n + c.x + 1];
    float32_t2 h = lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
    return lerp(h.x, h.y, gWater.rippleBlend);
}

// うねり (Gerstner 波) で動かした位置のずれ (x, y, z) と、山の度合い (w)
float32_t4 WaterGerstner(float32_t2 xz, float fade)
{
    float32_t3 offset = float32_t3(0.0f, 0.0f, 0.0f);
    float crest = 0.0f;
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        float32_t4 w = gWater.waves[i];
        float32_t4 wb = gWater.wavesB[i];
        float theta = w.z * dot(w.xy, xz) - wb.x * gWater.time;
        float s = sin(theta);
        float c = cos(theta);
        float amplitude = w.w * fade;
        offset.x += wb.y * amplitude * w.x * c;
        offset.z += wb.y * amplitude * w.y * c;
        offset.y += amplitude * s;
        crest += wb.y * w.z * amplitude * s;
    }
    return float32_t4(offset, crest);
}

#endif
