#include"Object3d.hlsli"

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    float32_t4x4 uvTransform;
    float shininess;            // 光沢度 (大きいほど鋭いハイライト)。0 以下ならライトの shininess を使う
    float32_t3 specularColor;   // 物体の鏡面反射色 (ハイライトの色)
};

struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float intensity;
    int32_t lightingMode; // 0:ランバート反射, 1:ハーフランバート反射
    float minBrightness;  // 世界の最低輝度 (0〜1)。光が届かなくても、元の色のこの割合は残す
    int32_t specularMode; // 鏡面反射 0:なし, 1:フォン (Phong), 2:ブリン・フォン (Blinn-Phong)
    float shininess;      // 標準の光沢度 (マテリアルの shininess が 0 以下のときに使う)
};

struct Camera
{
    float32_t4x4 viewProjection;
    float32_t3 worldPosition;   // カメラ (視点) のワールド座標
};

ConstantBuffer<Material> gMaterial : register(b0);

ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

ConstantBuffer<Camera> gCamera : register(b2);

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

            // 拡散反射
            float32_t3 diffuse =
                gMaterial.color.rgb *
                textureColor.rgb *
                lightAmount;

            // 鏡面反射 (フォン / ブリン・フォンの反射モデル)
            float32_t3 specular = float32_t3(0.0f, 0.0f, 0.0f);
            if (gDirectionalLight.specularMode == 1 || gDirectionalLight.specularMode == 2)
            {
                float shininess = gMaterial.shininess > 0.0f ? gMaterial.shininess : gDirectionalLight.shininess;
                shininess = max(shininess, 1.0f);

                // 物体表面からカメラへの向き (v)
                float32_t3 toEye = normalize(gCamera.worldPosition - input.worldPosition);

                float specularPow;
                if (gDirectionalLight.specularMode == 2)
                {
                    // ブリン・フォン : ライトへの向き (-l) とカメラへの向き (v) の中間 = ハーフベクトル (h)
                    float32_t3 halfVector = normalize(-gDirectionalLight.direction + toEye);
                    float NDotH = dot(normalize(input.normal), halfVector);
                    specularPow = pow(saturate(NDotH), shininess);
                }
                else
                {
                    // フォン : 入射光の反射ベクトル (r) とカメラへの向き (v)
                    float32_t3 reflectLight = reflect(gDirectionalLight.direction, normalize(input.normal));
                    float RdotE = dot(reflectLight, toEye);
                    specularPow = pow(saturate(RdotE), shininess);
                }

                specular =
                    gDirectionalLight.color.rgb *
                    gDirectionalLight.intensity *
                    specularPow *
                    gMaterial.specularColor;
            }

            // 拡散反射 + 鏡面反射
            output.color.rgb = diffuse + specular;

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