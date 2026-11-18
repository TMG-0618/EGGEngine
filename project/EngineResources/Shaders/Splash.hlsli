// ============================================================
// Splash : 水しぶきの粒 (WaterVolume。WaterSplash)。C++ の SplashConstants (WaterSplash.h) と同じ並び
//   粒の位置・速さは CPU で動かし、毎フレーム gDroplets に書く。頂点バッファは使わない。
//   粒 1 つ = 四角形 1 枚 (6 頂点)。飛ぶ向きに少し伸ばして、カメラの方を向ける
// ============================================================
#ifndef SPLASH_HLSLI
#define SPLASH_HLSLI

#include "CameraOcclusion.hlsli"
#include "PBRCommon.hlsli"

struct SplashConstants
{
    float32_t4 color;           // 粒の色 (a = 濃さ)
    float32_t3 toSun;           // 太陽への向き
    float32_t sunIntensity;
    float32_t3 sunColor;
    uint32_t dropletCount;
};

// 粒 1 つ : (位置 xyz, 大きさ), (速さ xyz, 濃さ)
struct SplashDroplet
{
    float32_t4 positionSize;
    float32_t4 velocityAlpha;
};

ConstantBuffer<SplashConstants> gSplash : register(b0);
ConstantBuffer<Camera> gCamera : register(b1);
StructuredBuffer<SplashDroplet> gDroplets : register(t0);

struct SplashVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 local : TEXCOORD0;       // 四角形の中の位置 (-1〜1)
    float32_t alpha : TEXCOORD1;
};

#endif
