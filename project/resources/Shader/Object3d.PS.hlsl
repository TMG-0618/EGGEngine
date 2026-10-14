#include"Object3d.hlsli"

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    float32_t4x4 uvTransform;
};

struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float intensity;
    int32_t lightingMode; // 0:ランバート反射, 1:ハーフランバート反射
    float minBrightness;  // 世界の最低輝度 (0〜1)。光が届かなくても、元の色のこの割合は残す
};

ConstantBuffer<Material> gMaterial : register(b0);

ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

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

    if (textureColor.a == 0.0)
    {
        discard;
    }
    
    PixelShaderOutput output;

    if (gMaterial.enableLighting != 0)
    {
        if (gDirectionalLight.lightingMode == 2)
        {
            // ライティングなし
            output.color = gMaterial.color * textureColor;
        }
        else
        {
            float NdotL = dot(normalize(input.normal), -gDirectionalLight.direction);

            float cos;
            if (gDirectionalLight.lightingMode == 1)
            {
                // ハーフランバート反射
                cos = pow(NdotL * 0.5f + 0.5f, 2.0f);
            }
            else
            {
                // ランバート反射
                cos = saturate(NdotL);
            }

            // 光の強さ。どんなに光が届かなくても minBrightness より暗くはしない (色が分かる程度に残す)
            float32_t3 lightAmount =
                gDirectionalLight.color.rgb *
                cos *
                gDirectionalLight.intensity;
            lightAmount = max(lightAmount, gDirectionalLight.minBrightness.xxx);

            output.color.rgb =
                gMaterial.color.rgb *
                textureColor.rgb *
                lightAmount;

            output.color.a =
                gMaterial.color.a *
                textureColor.a;
        }
    }
    else
    {
        output.color = gMaterial.color * textureColor;
    }
    
    if (output.color.a == 0.0)
    {
        discard;
    }

    return output;
}