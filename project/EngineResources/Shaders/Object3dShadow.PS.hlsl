// ============================================================
// Object3d.PS.hlsl の、平行光源の影 (シャドウマップ) を受ける版
//   シーンの影が有効で、オブジェクトの「影を受ける」がオンのモデルだけがこれで描かれる
//   (スプライトなどは今まで通り Object3d.PS.hlsl)。ライトの計算を変えるときは、両方を直すこと
// ============================================================
#include"Object3d.hlsli"
#include"ShadowCommon.hlsli"

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    float voxelLightSize;       // 0 より大きいと、ライト・影をこの大きさのドットのマスごとに当てる (Voxelize)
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

// スポットライト。位置から direction の向きに円錐状に光が出る
struct SpotLight
{
    float32_t4 color;       // ライトの色
    float32_t3 position;    // ライトの位置
    float32_t intensity;    // 輝度
    float32_t3 direction;   // スポットライトの方向
    float32_t distance;     // ライトの届く最大距離
    float32_t decay;        // 減衰率
    float32_t cosAngle;     // スポットライトの余弦 (この角度で光が 0 になる)
    float32_t cosFalloffStart; // Falloff の始まる角度の余弦 (ここまでは減衰しない)
    float32_t padding;
};

static const int32_t kMaxSpotLights = 4;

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
    float voxelLightSize;               // シーン全体のドットのライト (0 = 普通)
    float32_t2 padding;
    PointLight pointLights[kMaxPointLights];
    int32_t spotLightCount;             // 使うスポットライトの数
    float32_t3 padding2;
    SpotLight spotLights[kMaxSpotLights];
};

// カメラ (b2) : 視点の位置と、追う相手の前の物を透かす・粒子にする値
#include "CameraOcclusion.hlsli"
// 雨で濡れた見た目 (カメラの定数の wet* を使う)
#include "Weather.hlsli"

ConstantBuffer<Material> gMaterial : register(b0);

ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

ConstantBuffer<Camera> gCamera : register(b2);

struct PixelShaderOutput
{
    float32_t4 color : SV_TARGET0;
};

Texture2D<float32_t4> gTexture : register(t0);
SamplerState gSampler : register(s0);

ConstantBuffer<ShadowConstants> gShadow : register(b3);
Texture2D<float> gShadowMap : register(t1);
SamplerComparisonState gShadowSampler : register(s1);
Texture2DArray<float> gSpotShadowMaps : register(t2);
TextureCubeArray<float> gPointShadowMaps : register(t3);
ConstantBuffer<LocalShadowConstants> gLocalShadow : register(b4);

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
    CameraOcclusionClip(gCamera, input.worldPosition, input.position);
    // 雨・水たまりは、ドットのマスにそろえる前の位置で見る (水たまりのふちがマスの形にならないように)
    float32_t3 surfacePosition = input.worldPosition;
    // ドットのライト : ライト・影を当てる位置を、ドットのマスの面の真ん中にする (マスの中は同じ明るさ)
    input.worldPosition = VoxelLightPosition(gMaterial.voxelLightSize > 0.0f ? gMaterial.voxelLightSize : gDirectionalLight.voxelLightSize,
        input.worldPosition, input.normal);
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
        // 雨 (Rain コンポーネント) : 濡れて暗く、水たまり、波紋で法線を揺らす。wetGloss は最後の映り込みの強さ
        float wetGloss = ApplyWeatherLegacy(gCamera, surfacePosition, input.normal, albedo, normal);

        // 物体表面からカメラへの向き (v)
        float32_t3 toEye = normalize(gCamera.worldPosition - input.worldPosition);

        // ---- 平行光源 ----
        // 光の強さ。どんなに光が届かなくても minBrightness より暗くはしない (色が分かる程度に残す)
        float32_t3 directionalLight = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
        // 影 : 平行光源の光だけを遮る (最低輝度 = 環境光はそのまま残す)
        float shadow = SampleShadow(gShadow, gShadowMap, gShadowSampler, input.worldPosition, normal, -normalize(gDirectionalLight.direction));
        float32_t3 lightAmount = directionalLight * DiffuseFactor(normal, gDirectionalLight.direction) * shadow;
        lightAmount = max(lightAmount, gDirectionalLight.minBrightness.xxx);

        float32_t3 diffuseDirectionalLight = albedo * lightAmount;
        float32_t3 specularDirectionalLight =
            directionalLight *
            SpecularFactor(normal, gDirectionalLight.direction, toEye) *
            gMaterial.specularColor * shadow;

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
            float32_t3 pointLightColor = light.color.rgb * light.intensity * PointLightFactor(light, distance)
                * SamplePointShadow(gLocalShadow, gPointShadowMaps, gShadowSampler, i, input.worldPosition, normal, -pointLightDirection, light.position);

            diffusePointLight += albedo * pointLightColor * DiffuseFactor(normal, pointLightDirection);
            specularPointLight += pointLightColor * SpecularFactor(normal, pointLightDirection, toEye) * gMaterial.specularColor;
        }

        // ---- スポットライト ----
        float32_t3 diffuseSpotLight = float32_t3(0.0f, 0.0f, 0.0f);
        float32_t3 specularSpotLight = float32_t3(0.0f, 0.0f, 0.0f);
        int32_t spotLightCount = min(gDirectionalLight.spotLightCount, kMaxSpotLights);
        for (int32_t j = 0; j < spotLightCount; ++j)
        {
            SpotLight light = gDirectionalLight.spotLights[j];
            // 入射光 : スポットライトから物体表面への向き
            float32_t3 toSurface = input.worldPosition - light.position;
            float distance = length(toSurface);
            float32_t3 spotLightDirectionOnSurface = distance > 0.0001f ? toSurface / distance : light.direction;

            // 距離による減衰 (ポイントライトと同様)
            float attenuationFactor = pow(saturate(-distance / light.distance + 1.0f), light.decay);
            // 角度による減衰 (Falloff) : falloffStart までは 1、angle で 0
            //   (cosFalloffStart > cosAngle になるよう、C++ 側 (Light::SetSpotLight) で検証済み)
            float cosAngle = dot(spotLightDirectionOnSurface, light.direction);
            float falloffFactor = saturate((cosAngle - light.cosAngle) / (light.cosFalloffStart - light.cosAngle));

            float32_t3 spotLightColor = light.color.rgb * light.intensity * attenuationFactor * falloffFactor
                * SampleSpotShadow(gLocalShadow, gSpotShadowMaps, gShadowSampler, j, input.worldPosition, normal, -spotLightDirectionOnSurface, distance);

            diffuseSpotLight += albedo * spotLightColor * DiffuseFactor(normal, spotLightDirectionOnSurface);
            specularSpotLight += spotLightColor * SpecularFactor(normal, spotLightDirectionOnSurface, toEye) * gMaterial.specularColor;
        }

        // 平行光源・ポイントライト・スポットライトの拡散反射・鏡面反射をすべて足す
        output.color.rgb =
            diffuseDirectionalLight + specularDirectionalLight +
            diffusePointLight + specularPointLight +
            diffuseSpotLight + specularSpotLight;
        // 濡れた面の映り込みと、太陽の鋭いハイライト
        output.color.rgb += WeatherLegacyReflection(gCamera, wetGloss, normal, toEye, -normalize(gDirectionalLight.direction), directionalLight * shadow);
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
