#include "Particle.hlsli"

struct Material
{
    float32_t4 color;
    int32_t enableLighting; // パーティクルでは「テクスチャの明るさを透明度に使う」フラグ (Particle::SetAlphaFromTextureBrightness)
    float32_t4x4 uvTransform;
};

ConstantBuffer<Material> gMaterial : register(b0);

struct PixelShaderOutput
{
    float32_t4 color : SV_TARGET0;
};

Texture2D<float32_t4> gTexture : register(t0);
SamplerState gSampler : register(s0);

PixelShaderOutput main(VertexShaderOutput input)
{
    float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    // 透明度の無い画像 (黒背景に白い丸など) を、明るさ = 透明度として使う。色は白にして、パーティクルの色をそのまま出す
    if (gMaterial.enableLighting != 0)
    {
        float mask = max(textureColor.r, max(textureColor.g, textureColor.b));
        textureColor = float4(1.0f, 1.0f, 1.0f, mask * textureColor.a);
    }

    PixelShaderOutput output;
    output.color = gMaterial.color * textureColor * input.color; // ★ input.color を追加で掛ける

    if (output.color.a == 0.0)
    {
        discard;
    }

    return output;
}