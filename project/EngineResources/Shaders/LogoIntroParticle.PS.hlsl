#include "LogoIntro.hlsli"

struct ParticleOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 corner : TEXCOORD0;
    float32_t3 color : TEXCOORD1;
};

// 柔らかい点 (足し合わせで描く)
float32_t4 main(ParticleOutput input) : SV_TARGET0
{
    float d = dot(input.corner, input.corner);
    float a = saturate(1.0f - d);
    a *= a;
    return float32_t4(input.color * a, 0.0f);
}
