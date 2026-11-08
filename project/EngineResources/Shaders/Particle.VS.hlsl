#include "Particle.hlsli"

struct World
{
    float32_t4x4 matWorld;
};

struct ViewProjection
{
    float32_t4x4 viewProjection;
};

struct ParticleColor
{
    float32_t4 color;
};

StructuredBuffer<World> gWorld : register(t0);
StructuredBuffer<ViewProjection> gViewProjection : register(t1);
StructuredBuffer<ParticleColor> gParticleColor : register(t2); // ★追加

struct VertexShaderInput
{
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal : NORMAL0;
};

VertexShaderOutput main(VertexShaderInput input, uint32_t instanceId : SV_InstanceID)
{
    VertexShaderOutput output;

    float32_t4x4 wvp = mul(gWorld[instanceId].matWorld, gViewProjection[instanceId].viewProjection);

    output.position = mul(input.position, wvp);
    output.texcoord = input.texcoord;
    output.normal = normalize(mul(input.normal, (float32_t3x3) gWorld[instanceId].matWorld));
    output.color = gParticleColor[instanceId].color; // ★追加

    return output;
}