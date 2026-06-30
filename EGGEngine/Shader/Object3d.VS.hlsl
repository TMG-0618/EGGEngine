#include"Object3d.hlsli"

struct World
{
    float32_t4x4 matWorld;
};

struct ViewProjection
{
    float32_t4x4 viewProjection;
};

ConstantBuffer<World> gWorld : register(b0);
ConstantBuffer<ViewProjection> gViewProjection : register(b1);

struct VertexShaderInput
{
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal : NORMAL0;
};

VertexShaderOutput main(VertexShaderInput input)
{
    VertexShaderOutput output;

    float32_t4x4 wvp = mul(gWorld.matWorld, gViewProjection.viewProjection);

    output.position = mul(input.position, wvp);
    output.texcoord = input.texcoord;
    output.normal = normalize(mul(input.normal, (float32_t3x3) gWorld.matWorld));
    return output;
}
