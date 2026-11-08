#include "LogoIntro.hlsli"

struct FloorOutput
{
    float32_t4 position : SV_POSITION;
    float32_t3 world : TEXCOORD0;
};

// 濡れた黒い床 : 先に描いた「床に映ったロゴ」の上に半透明で重ねる (濡れている所ほど透けて、映り込みがはっきり見える)
float32_t4 main(FloorOutput input) : SV_TARGET0
{
    float32_t2 p = input.world.xz;
    float wet = smoothstep(0.35f, 0.75f, ValueNoise(p * 0.45f) * 0.65f + ValueNoise(p * 1.7f) * 0.35f);
    float grit = ValueNoise(p * 14.0f) * 0.5f + ValueNoise(p * 37.0f) * 0.5f;
    // 遠くほど暗く、映り込みも消える (背景に溶ける)
    float far = saturate((input.world.z - 2.0f) / 14.0f);
    // 斜めから見るほどよく映る (フレネル)
    float32_t3 view = normalize(gCameraPosition - input.world);
    float fresnel = 0.35f + 0.65f * pow(1.0f - saturate(view.y), 4.0f);
    float reflectAmount = saturate(fresnel * lerp(0.35f, 0.95f, wet) * (1.0f - far));
    // 床そのものの色 (左上からの光がうっすら当たる)
    float lit = exp(-pow((input.world.x + 1.0f) / 6.0f, 2.0f)) * exp(-pow((input.world.z - 1.0f) / 5.0f, 2.0f));
    float v = (0.0008f + 0.006f * lit * (0.6f + 0.6f * grit)) * gFade;
    // a = 床の色を置く割合 (残りは映り込み)。遠くは透けて、後ろの背景 (奥の暗がり) に溶ける
    return float32_t4(v * 0.95f, v, v * 1.05f, (1.0f - reflectAmount) * (1.0f - far));
}
