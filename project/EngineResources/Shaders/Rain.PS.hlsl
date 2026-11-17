#include "Rain.hlsli"

float32_t4 main(RainVertexOutput input) : SV_TARGET0
{
    // 横は真ん中ほど濃く、先 (下の端) ほど濃い
    float across = saturate(1.0f - input.local.x * input.local.x);
    float along = lerp(0.2f, 1.0f, input.local.y);
    float alpha = gRain.color.a * across * along * input.fade;
    if (alpha <= 0.002f)
    {
        discard;
    }
    return float32_t4(gRain.color.rgb * gRain.brightness, saturate(alpha));
}
