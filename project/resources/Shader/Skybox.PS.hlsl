#include "Skybox.hlsli"
#include "PBRCommon.hlsli"

// C++ の Environment の SkyboxConstants と 1:1
struct SkyboxConstants
{
    float32_t4x4 inverseViewProjection;     // 画面 → ワールド
    float32_t blur;                         // ぼかし (環境マップのミップ。0 = くっきり)
    float32_t3 padding;
};

ConstantBuffer<SkyboxConstants> gSkybox : register(b0);
ConstantBuffer<EnvironmentConstants> gEnvironment : register(b1);
TextureCube<float32_t4> gEnvironmentMap : register(t0);
SamplerState gSampler : register(s0);

float32_t4 main(SkyboxVertexOutput input) : SV_TARGET0
{
    // 画面の点の、手前の面と奥の面の位置から、視線の向きを求める
    float32_t4 nearPoint = mul(float32_t4(input.ndc, 0.0f, 1.0f), gSkybox.inverseViewProjection);
    float32_t4 farPoint = mul(float32_t4(input.ndc, 1.0f, 1.0f), gSkybox.inverseViewProjection);
    float32_t3 direction = normalize(farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w);
    direction = RotateEnvironment(direction, gEnvironment);
    float32_t3 color = gEnvironmentMap.SampleLevel(gSampler, direction, gSkybox.blur).rgb * gEnvironment.skyboxIntensity;
    return float32_t4(ApplyExposureTonemap(color, gEnvironment), 1.0f);
}
