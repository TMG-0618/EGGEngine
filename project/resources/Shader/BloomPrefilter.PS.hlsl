#include "PostProcess.hlsli"

// ブルームの 1 段目 : HDR の画面を半分に縮めながら、しきい値より明るい所だけを取り出す
float32_t4 main(PostVertexOutput input) : SV_TARGET0
{
    float32_t3 color = Downsample13(input.uv, gPost.texelSize) * gPost.exposure;
    color = min(color, 64.0f);      // ごく小さく明るすぎる点 (チラつきの元) を抑える
    // しきい値 (ソフトニー : しきい値の前後をなめらかにつなぐ)
    float brightness = max(color.r, max(color.g, color.b));
    float knee = max(gPost.bloomKnee, 1e-4f);
    float soft = clamp(brightness - gPost.bloomThreshold + knee, 0.0f, 2.0f * knee);
    soft = soft * soft / (4.0f * knee);
    float contribution = max(soft, brightness - gPost.bloomThreshold) / max(brightness, 1e-4f);
    return float32_t4(color * contribution, 1.0f);
}
