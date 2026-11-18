#include "Splash.hlsli"

ConstantBuffer<EnvironmentConstants> gEnvironment : register(b2);

float32_t4 main(SplashVertexOutput input) : SV_TARGET0
{
    // まるい粒 : ふちは薄く、上の方に小さな光 (水の粒が光を返す所)
    float r2 = dot(input.local, input.local);
    if (r2 >= 1.0f)
    {
        discard;
    }
    float body = 1.0f - r2;
    float highlight = saturate(1.0f - length(input.local - float32_t2(-0.3f, 0.35f)) * 2.8f);

    float32_t3 ambient = EvaluateSH(RotateEnvironment(float32_t3(0.0f, 1.0f, 0.0f), gEnvironment), gEnvironment) * gEnvironment.diffuseIntensity;
    float32_t3 sun = gSplash.sunColor * gSplash.sunIntensity;
    float32_t3 light = ambient + sun * (0.4f + 0.6f * saturate(gSplash.toSun.y));
    float32_t3 color = gSplash.color.rgb * light * (0.75f + 0.25f * body) + sun * highlight * highlight * 0.8f;

    float alpha = saturate(gSplash.color.a * input.alpha * smoothstep(0.0f, 0.6f, body));
    color = ApplyExposureTonemap(color, gEnvironment);
    // アルファを掛けた色 (水面と同じ合わせ方)
    return float32_t4(color * alpha, alpha);
}
