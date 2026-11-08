#include "PostProcess.hlsli"
#include "PBRCommon.hlsli"

// ============================================================
// 仕上げ : HDR の画面 + ブルーム → 露出・色の調整・トーンマップ → シーンの画面 (sRGB)
//   gSource  : HDR の画面 (a = 何かを描いた所は 1、何も描いていない所は 0)
//   gSource2 : ブルーム (1 段目)
//   何も描いていない所は、元の画面 (3D より前に描かれた物・クリア色) を残し、ブルームの光だけを足す。
//   画面の四隅を暗くするのは、元の画面にも掛ける (2 つ目の出力 = 元の画面に掛ける倍率)
// ============================================================

struct ResolveOutput
{
    float32_t4 color : SV_TARGET0;      // 足す色 (透明度を掛け済み)
    float32_t4 destScale : SV_TARGET1;  // 元の画面に掛ける倍率
};

static const float32_t3 kLuminance = float32_t3(0.2126f, 0.7152f, 0.0722f);

// HDR の色 → 画面の色 (露出・色温度・コントラスト・彩度・トーンマップ・リフト / ガンマ / ゲイン)
float32_t3 Grade(float32_t3 color)
{
    color = max(color, 0.0f) * gPost.exposure * gPost.whiteBalance.rgb * gPost.colorFilter.rgb;
    // コントラスト : 対数の明るさで、中間の灰色 (0.18) を中心に伸ばす / 縮める
    const float middleGray = 0.18f;
    float32_t3 logColor = log2(color + 1e-5f) - log2(middleGray);
    color = exp2(logColor * (1.0f + gPost.contrast) + log2(middleGray)) - 1e-5f;
    color = max(color, 0.0f);
    // 彩度
    float luminance = dot(color, kLuminance);
    color = max(lerp(luminance.xxx, color, 1.0f + gPost.saturation), 0.0f);
    // トーンマップ
    if (gPost.tonemap == 1) color = TonemapACES(color);
    else if (gPost.tonemap == 2) color = TonemapNeutral(color);
    else if (gPost.tonemap == 3) color = color / (1.0f + color);
    else color = saturate(color);
    // リフト / ガンマ / ゲイン (画面の色で)
    color = gPost.gain.rgb * (color + gPost.lift.rgb * (1.0f - color));
    color = pow(max(color, 0.0f), 1.0f / max(gPost.gamma.rgb, 0.01f));
    return saturate(color);
}

float Hash(float32_t2 p)
{
    return frac(sin(dot(p, float32_t2(12.9898f, 78.233f))) * 43758.5453f);
}

ResolveOutput main(PostVertexOutput input)
{
    float32_t4 scene = gSource.SampleLevel(gLinearClamp, input.uv, 0.0f);
    float32_t3 bloom = float32_t3(0.0f, 0.0f, 0.0f);
    if (gPost.bloomEnabled != 0)
    {
        // ブルームは露出を掛けた後の明るさで作っているので、ここでは露出を外しておく (Grade でまた掛かる)
        bloom = gSource2.SampleLevel(gLinearClamp, input.uv, 0.0f).rgb * gPost.bloomIntensity * gPost.bloomTint.rgb
            / max(gPost.exposure, 1e-4f);
    }
    float alpha = saturate(scene.a);
    // 描いた所 : 画面 + ブルーム。何も描いていない所 : ブルームだけ (元の画面に足す)
    float32_t3 drawn = Grade(scene.rgb + bloom);
    float32_t3 glowOnly = Grade(bloom);

    // 画面の四隅を暗くする
    float32_t2 d = (input.uv - 0.5f) * float32_t2(gPost.aspect, 1.0f);
    float radius = length(d) / (0.5f * sqrt(gPost.aspect * gPost.aspect + 1.0f));    // 中心 0、四隅 1
    float vignette = 1.0f - gPost.vignetteIntensity * smoothstep(0.35f, 0.35f + 0.65f * max(gPost.vignetteSmoothness, 0.05f), radius);

    float32_t3 color = (drawn * alpha + glowOnly * (1.0f - alpha)) * vignette;
    // フィルムの粒子
    if (gPost.grain > 0.0f)
    {
        float noise = Hash(input.uv * float32_t2(1920.0f, 1080.0f) + gPost.time) - 0.5f;
        float luminance = dot(color, kLuminance);
        color = max(color + noise * gPost.grain * 0.2f * (1.0f - luminance * 0.6f), 0.0f);
    }

    ResolveOutput output;
    output.color = float32_t4(color, alpha);
    output.destScale = float32_t4(((1.0f - alpha) * vignette).xxx, 1.0f);
    return output;
}
