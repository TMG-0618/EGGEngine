#include "LogoIntro.hlsli"

struct MeshInput
{
    float32_t3 position : POSITION0;
    float32_t3 normal : NORMAL0;
    float32_t2 uv : TEXCOORD0;
    float32_t2 arrival : TEXCOORD1;     // x = 粒子が集まってきて、ここがクロームになる時刻 / y = 0 エンブレム・1 文字
};

struct MeshOutput
{
    float32_t4 position : SV_POSITION;
    float32_t3 world : TEXCOORD0;
    float32_t3 normal : TEXCOORD1;
    float32_t2 uv : TEXCOORD2;
    float arrival : TEXCOORD3;
};

MeshOutput main(MeshInput input)
{
    MeshOutput output;
    float32_t3 world = MirrorPosition(input.position);
    output.world = world;
    output.normal = MirrorNormal(input.normal);
    output.uv = input.uv;
    output.arrival = input.arrival.x;
    output.position = mul(float32_t4(world, 1.0f), gViewProjection);
    return output;
}
