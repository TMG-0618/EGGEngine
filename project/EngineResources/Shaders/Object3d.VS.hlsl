#include"Object3d.hlsli"

struct World
{
    float32_t4x4 matWorld;
    float32_t4x4 matWorldInverseTranspose;  // ワールド行列の逆転置行列 (法線の変換用。非均一スケールでも法線が面に垂直なまま)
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
    // 法線は逆転置行列で変換する (ワールド行列のままだと、非均一スケールで法線が面から傾き、ハイライトがずれる)
    output.normal = normalize(mul(input.normal, (float32_t3x3) gWorld.matWorldInverseTranspose));
    output.worldPosition = mul(input.position, gWorld.matWorld).xyz;
    return output;
}
