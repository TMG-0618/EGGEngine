#include"Object3d.hlsli"

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    float32_t4x4 uvTransform;
    float shininess;            // 光沢度 (大きいほど鋭いハイライト)。0 以下ならライトの shininess を使う
    float32_t3 specularColor;   // 物体の鏡面反射色 (ハイライトの色)
};

// ポイントライト (点光源)。位置から全方向に光が出て、離れるほど暗くなる
struct PointLight
{
    float32_t4 color;     // ライトの色
    float32_t3 position;  // ライトの位置 (ワールド座標)
    float intensity;      // 輝度
    float radius;         // ライトの届く最大距離 (attenuation == 0 のとき)
    float decay;          // 減衰率。大きいほど急に暗くなる (attenuation == 0 のとき)
    int32_t attenuation;  // 減衰の仕方 0:範囲と減衰率, 1:逆二乗の法則
    float padding;
};

static const int32_t kMaxPointLights = 4;

// 平行光源 + ポイントライト (C++ の Light と 1:1)
struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float intensity;
    int32_t lightingMode; // 0:ランバート反射, 1:ハーフランバート反射
    float minBrightness;  // 世界の最低輝度 (0〜1)。光が届かなくても、元の色のこの割合は残す
    int32_t specularMode; // 鏡面反射 0:なし, 1:フォン (Phong), 2:ブリン・フォン (Blinn-Phong)
    float shininess;      // 標準の光沢度 (マテリアルの shininess が 0 以下のときに使う)
    int32_t pointLightCount;            // 使うポイントライトの数
    float32_t3 padding;
    PointLight pointLights[kMaxPointLights];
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

// 拡散反射の強さ (lightDirection : 光が進む向き = 光源から物体へ)
float DiffuseFactor(float32_t3 normal, float32_t3 lightDirection)
{
    float NdotL = dot(normal, -lightDirection);
    if (gDirectionalLight.lightingMode == 1)
    {
        // ハーフランバート反射
        return pow(NdotL * 0.5f + 0.5f, 2.0f);
    }
    // ランバート反射
    return saturate(NdotL);
}

// 鏡面反射の強さ (フォン / ブリン・フォン)。鏡面反射なしなら 0
float SpecularFactor(float32_t3 normal, float32_t3 lightDirection, float32_t3 toEye)
{
    if (gDirectionalLight.specularMode != 1 && gDirectionalLight.specularMode != 2)
    {
        return 0.0f;
    }
    float shininess = gMaterial.shininess > 0.0f ? gMaterial.shininess : gDirectionalLight.shininess;
    shininess = max(shininess, 1.0f);

    if (gDirectionalLight.specularMode == 2)
    {
        // ブリン・フォン : ライトへの向き (-l) とカメラへの向き (v) の中間 = ハーフベクトル (h)
        float32_t3 halfVector = normalize(-lightDirection + toEye);
        float NDotH = dot(normal, halfVector);
        return pow(saturate(NDotH), shininess);
    }
    // フォン : 入射光の反射ベクトル (r) とカメラへの向き (v)
    float32_t3 reflectLight = reflect(lightDirection, normal);
    float RdotE = dot(reflectLight, toEye);
    return pow(saturate(RdotE), shininess);
}

// ポイントライトの減衰係数 (距離 0 で 1、離れるほど 0 に近づく)
float PointLightFactor(PointLight light, float distance)
{
    if (light.attenuation == 1)
    {
        // 逆二乗の法則。距離 0 で無限大にならないよう、ごく近くは少しだけ抑える
        return 1.0f / max(distance * distance, 0.0001f);
    }
    // 範囲と減衰率 : radius で 0、指数 (decay) で減衰の仕方を調整する
    return pow(saturate(-distance / max(light.radius, 0.001f) + 1.0f), light.decay);
}

PixelShaderOutput main(VertexShaderOutput input)
{
    float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);

    float4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    if (textureColor.a == 0.0)
    {
        discard;
    }
    
    PixelShaderOutput output;

    if (gMaterial.enableLighting != 0 && gDirectionalLight.lightingMode != 2)
    {
        float32_t3 normal = normalize(input.normal);
        float32_t3 albedo = gMaterial.color.rgb * textureColor.rgb;

        // 物体表面からカメラへの向き (v)
        float32_t3 toEye = normalize(gCamera.worldPosition - input.worldPosition);

        // ---- 平行光源 ----
        // 光の強さ。どんなに光が届かなくても minBrightness より暗くはしない (色が分かる程度に残す)
        float32_t3 directionalLight = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
        float32_t3 lightAmount = directionalLight * DiffuseFactor(normal, gDirectionalLight.direction);
        lightAmount = max(lightAmount, gDirectionalLight.minBrightness.xxx);

        float32_t3 diffuseDirectionalLight = albedo * lightAmount;
        float32_t3 specularDirectionalLight =
            directionalLight *
            SpecularFactor(normal, gDirectionalLight.direction, toEye) *
            gMaterial.specularColor;

        // ---- ポイントライト ----
        float32_t3 diffusePointLight = float32_t3(0.0f, 0.0f, 0.0f);
        float32_t3 specularPointLight = float32_t3(0.0f, 0.0f, 0.0f);
        int32_t pointLightCount = min(gDirectionalLight.pointLightCount, kMaxPointLights);
        for (int32_t i = 0; i < pointLightCount; ++i)
        {
            PointLight light = gDirectionalLight.pointLights[i];
            // 入射光 : ポイントライトから物体表面への向き
            float32_t3 toSurface = input.worldPosition - light.position;
            float distance = length(toSurface);
            float32_t3 pointLightDirection = distance > 0.0001f ? toSurface / distance : -normal;
            // 色は PointLight のもの × 輝度 × 減衰係数
            float32_t3 pointLightColor = light.color.rgb * light.intensity * PointLightFactor(light, distance);

            diffusePointLight += albedo * pointLightColor * DiffuseFactor(normal, pointLightDirection);
            specularPointLight += pointLightColor * SpecularFactor(normal, pointLightDirection, toEye) * gMaterial.specularColor;
        }

        // 平行光源とポイントライトの拡散反射・鏡面反射をすべて足す
        output.color.rgb = diffuseDirectionalLight + specularDirectionalLight + diffusePointLight + specularPointLight;
        output.color.a = gMaterial.color.a * textureColor.a;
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