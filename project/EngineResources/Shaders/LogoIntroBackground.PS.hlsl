#include "LogoIntro.hlsli"

struct FullscreenOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 uv : TEXCOORD0;
};

// 背景 : ほぼ真っ黒。左上から差す光の中に、うっすら漂う煙 (もや)
float32_t4 main(FullscreenOutput input) : SV_TARGET0
{
    float32_t2 uv = input.uv;
    float aspect = gScreenSize.x / max(gScreenSize.y, 1.0f);
    float32_t2 p = float32_t2((uv.x - 0.5f) * aspect, uv.y - 0.5f);
    // 光の筋 (左上から斜めに)
    float32_t2 lightDir = normalize(float32_t2(0.55f, 1.0f));
    float32_t2 fromLight = p - float32_t2(-0.55f, -0.75f);
    float along = dot(fromLight, lightDir);
    float across = abs(fromLight.x * lightDir.y - fromLight.y * lightDir.x);
    float shaft = exp(-pow(across / (0.18f + along * 0.25f), 2.0f)) * saturate(1.0f - along * 0.7f);
    // ゆっくり動くもや
    float t = gTime * 0.05f;
    float haze = ValueNoise(p * 3.0f + float32_t2(t, -t * 0.5f)) * 0.6f + ValueNoise(p * 7.0f - float32_t2(t * 1.7f, 0.0f)) * 0.4f;
    float glow = exp(-dot(p - float32_t2(0.0f, -0.05f), p - float32_t2(0.0f, -0.05f)) * 3.5f);    // ロゴの後ろが少しだけ明るい
    float v = 0.0012f + shaft * (0.010f + 0.012f * haze) + glow * 0.004f * (0.6f + 0.8f * haze);
    v *= gFade;
    return float32_t4(v * 0.93f, v * 0.97f, v * 1.06f, 1.0f);
}
