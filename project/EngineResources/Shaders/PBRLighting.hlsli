#ifndef PBR_LIGHTING_HLSLI
#define PBR_LIGHTING_HLSLI

#include "Object3d.hlsli"
#include "PBRCommon.hlsli"
#include "ShadowCommon.hlsli"

// ============================================================
// PBRLighting : PBR (物理ベースレンダリング) のライトの計算 (PBR.PS.hlsl とマテリアルグラフのシェーダーで共通)
//   直接光   : 平行光源・ポイントライト・スポットライト (Cook-Torrance : GGX + Smith + Schlick)
//   環境光   : IBL (拡散光 = SH、映り込み = プリフィルタ済みキューブマップ)
//   仕上げ   : 露出とトーンマップ
//
//   使い方 : 素材 (PBRSurface) を作って ShadePBR に渡す
//     PBR.PS.hlsl                 : Material コンポーネントの値とマップから作る
//     マテリアルグラフのシェーダー : MaterialGraph::Generate がノードから作る (b6 にグラフの値、t1〜t4 にグラフの画像)
// ============================================================

// C++ の PBR::MaterialConstants と 1:1
struct PBRMaterial
{
    float32_t4 baseColor;               // 下地の色 (リニア。a = 不透明度)
    float32_t4x4 uvTransform;
    float32_t3 emissive;                // 自己発光 (色 × 強さ。リニア)
    float32_t metallic;                 // 0 : 非金属, 1 : 金属
    float32_t roughness;                // 0 : ツルツル, 1 : ザラザラ
    float32_t normalStrength;           // ノーマルマップの強さ
    float32_t occlusionStrength;        // オクルージョンマップの強さ
    float32_t specular;                 // 非金属の反射率 (0.5 で F0 = 0.04)
    float32_t environmentReflections;   // 環境の映り込みの強さ (オブジェクトごと)
    int32_t mapFlags;                   // 使うテクスチャ (下の kMap*)
    float32_t receiveShadows;           // 1 : 影を受ける, 0 : 受けない
    float32_t padding;
};

static const int32_t kMapNormal = 1 << 1;
static const int32_t kMapMetallicRoughness = 1 << 2;
static const int32_t kMapOcclusion = 1 << 3;
static const int32_t kMapEmission = 1 << 4;
static const int32_t kMapNormalDirectX = 1 << 5;    // ノーマルマップの緑が「下向き」(DirectX 形式)
static const int32_t kEmissionFromBase = 1 << 6;    // 発光 × 下地の色 (モデルの色・テクスチャのまま光らせる)

// ---- ライト (Object3d.PS.hlsl と同じ並び) ----
struct PointLight
{
    float32_t4 color;
    float32_t3 position;
    float intensity;
    float radius;
    float decay;
    int32_t attenuation;
    float padding;
};

static const int32_t kMaxPointLights = 4;

struct SpotLight
{
    float32_t4 color;
    float32_t3 position;
    float32_t intensity;
    float32_t3 direction;
    float32_t distance;
    float32_t decay;
    float32_t cosAngle;
    float32_t cosFalloffStart;
    float32_t padding;
};

static const int32_t kMaxSpotLights = 4;

struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float intensity;
    int32_t lightingMode;
    float minBrightness;
    int32_t specularMode;
    float shininess;
    int32_t pointLightCount;
    float voxelLightSize;               // シーン全体のドットのライト (0 = 普通)
    float32_t2 padding;
    PointLight pointLights[kMaxPointLights];
    int32_t spotLightCount;
    float32_t3 padding2;
    SpotLight spotLights[kMaxSpotLights];
};

// カメラ (b2) : 視点の位置と、追う相手の前の物を透かす・粒子にする値
#include "CameraOcclusion.hlsli"
// 雨で濡れた見た目 (カメラの定数の wet* を使う)
#include "Weather.hlsli"

ConstantBuffer<PBRMaterial> gMaterial : register(b0);
ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);
ConstantBuffer<Camera> gCamera : register(b2);
ConstantBuffer<EnvironmentConstants> gEnvironment : register(b3);
ConstantBuffer<ShadowConstants> gShadow : register(b4);

Texture2D<float32_t4> gBaseMap : register(t0);
Texture2D<float32_t4> gNormalMap : register(t1);
Texture2D<float32_t4> gMetallicRoughnessMap : register(t2);   // G = 粗さ, B = 金属 (glTF と同じ)
Texture2D<float32_t4> gOcclusionMap : register(t3);           // R = 遮蔽
Texture2D<float32_t4> gEmissionMap : register(t4);
TextureCube<float32_t4> gEnvironmentMap : register(t5);
SamplerState gSampler : register(s0);       // くり返し
SamplerState gClampSampler : register(s1);  // 端で止める (環境マップ)
Texture2D<float> gShadowMap : register(t6);
SamplerComparisonState gShadowSampler : register(s2);
Texture2DArray<float> gSpotShadowMaps : register(t7);
TextureCubeArray<float> gPointShadowMaps : register(t8);
ConstantBuffer<LocalShadowConstants> gLocalShadow : register(b5);

struct PixelShaderOutput
{
    float32_t4 color : SV_TARGET0;
};

static const float kPi = 3.14159265f;

// ---- BRDF ----
float DistributionGGX(float NdotH, float alpha)
{
    float a2 = alpha * alpha;
    float d = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    return a2 / (kPi * d * d);
}

// 高さ相関 Smith の可視項 (G / (4 NdotL NdotV) を含む)
float VisibilitySmithGGX(float NdotV, float NdotL, float alpha)
{
    float a2 = alpha * alpha;
    float gv = NdotL * sqrt(NdotV * NdotV * (1.0f - a2) + a2);
    float gl = NdotV * sqrt(NdotL * NdotL * (1.0f - a2) + a2);
    return 0.5f / max(gv + gl, 1e-5f);
}

float32_t3 FresnelSchlick(float32_t3 f0, float VdotH)
{
    float f = pow(1.0f - VdotH, 5.0f);
    return f0 + (1.0f - f0) * f;
}

// 粗さを考えたフレネル (環境光用)
float32_t3 FresnelSchlickRoughness(float32_t3 f0, float NdotV, float roughness)
{
    float f = pow(1.0f - NdotV, 5.0f);
    return f0 + (max((1.0f - roughness).xxx, f0) - f0) * f;
}

// 環境の映り込みの BRDF の積分の近似 (Karis。表を使わない版)
float32_t3 EnvironmentBRDF(float32_t3 f0, float roughness, float NdotV)
{
    const float32_t4 c0 = float32_t4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float32_t4 c1 = float32_t4(1.0f, 0.0425f, 1.04f, -0.04f);
    float32_t4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28f * NdotV)) * r.x + r.y;
    float32_t2 ab = float32_t2(-1.04f, 1.04f) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

// 1 つのライトからの光 (L : 表面からライトへの向き、radiance : 届いた光の色 × 強さ)
float32_t3 ShadeLight(float32_t3 L, float32_t3 radiance, float32_t3 N, float32_t3 V, float NdotV,
    float32_t3 albedo, float32_t3 f0, float metallic, float alpha)
{
    float NdotL = saturate(dot(N, L));
    if (NdotL <= 0.0f)
    {
        return float32_t3(0.0f, 0.0f, 0.0f);
    }
    float32_t3 H = normalize(L + V);
    float NdotH = saturate(dot(N, H));
    float VdotH = saturate(dot(V, H));
    float32_t3 F = FresnelSchlick(f0, VdotH);
    float32_t3 specular = DistributionGGX(NdotH, alpha) * VisibilitySmithGGX(NdotV, NdotL, alpha) * F;
    float32_t3 kd = (1.0f - F) * (1.0f - metallic);
    // 拡散反射は「albedo × NdotL」(π で割らない。今までのランバートと同じ明るさ) にそろえるので、鏡面反射は π 倍
    return (kd * albedo + specular * kPi) * radiance * NdotL;
}

// ポイントライトの減衰 (Object3d.PS.hlsl と同じ)
float PointLightFactor(PointLight light, float distance)
{
    if (light.attenuation == 1)
    {
        return 1.0f / max(distance * distance, 0.0001f);
    }
    return pow(saturate(-distance / max(light.radius, 0.001f) + 1.0f), light.decay);
}

// ノーマルマップ : UV と位置の変化から接空間を作る (頂点に接線が無くても使える)
float32_t3 PerturbNormal(float32_t3 N, float32_t3 worldPosition, float32_t2 uv, float32_t3 mapNormal)
{
    float32_t3 dp1 = ddx(worldPosition);
    float32_t3 dp2 = ddy(worldPosition);
    float32_t2 duv1 = ddx(uv);
    float32_t2 duv2 = ddy(uv);
    float32_t3 dp2perp = cross(dp2, N);
    float32_t3 dp1perp = cross(N, dp1);
    float32_t3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    float32_t3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float lengthSq = max(dot(T, T), dot(B, B));
    if (lengthSq < 1e-20f)
    {
        return N;   // UV が変化しない面 (UV が無いモデルなど)
    }
    float invLength = rsqrt(lengthSq);
    float32_t3x3 tbn = float32_t3x3(T * invLength, B * invLength, N);
    return normalize(mul(mapNormal, tbn));
}

// ---- 素材 (ShadePBR に渡す) ----
struct PBRSurface
{
    float32_t3 baseColor;   // 下地の色 (リニア)
    float32_t alpha;        // 不透明度 (0 以下の所は描かない)
    float32_t metallic;     // 0 : 非金属, 1 : 金属
    float32_t roughness;    // 0 : ツルツル, 1 : ザラザラ
    float32_t3 emission;    // 自己発光 (リニア。色 × 強さ)
    float32_t occlusion;    // くぼみの暗さ (1 = 暗くしない)
    float32_t3 normalTS;    // 凹凸 (接空間。z が面の向き)。hasNormal のときだけ使う
    int32_t hasNormal;
};

// Material の UV の変換 (tiling / offset とモデルの UV 変換) をした UV
float32_t2 PBRMaterialUV(VertexShaderOutput input)
{
    return mul(float32_t4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform).xy;
}

// 素材をライトで照らした色 (露出・トーンマップ込み)
PixelShaderOutput ShadePBR(VertexShaderOutput input, PBRSurface surface, float32_t2 uv)
{
    CameraOcclusionClip(gCamera, input.worldPosition, input.position);
    // 雨・水たまりは、ドットのマスにそろえる前の位置で見る (水たまりのふちがマスの形にならないように)
    float32_t3 surfacePosition = input.worldPosition;
    // ドットのライト (シーン全体のボクセルの設定) : ライト・影を、ドットのマスごとに当てる
    input.worldPosition = VoxelLightPosition(gDirectionalLight.voxelLightSize, input.worldPosition, input.normal);
    if (surface.alpha <= 0.0f)
    {
        discard;
    }

    // ---- 素材 ----
    float metallic = saturate(surface.metallic);
    float roughness = clamp(surface.roughness, 0.045f, 1.0f);     // 0 だとハイライトが点になって消える
    float alpha = roughness * roughness;

    float32_t3 N = normalize(input.normal);
    if (surface.hasNormal)
    {
        N = PerturbNormal(N, input.worldPosition, uv, normalize(surface.normalTS));
    }

    float32_t3 albedo = max(surface.baseColor, 0.0f);
    // 雨 (Rain コンポーネント) : 濡れて暗く・ツルツルに、水たまりは水の面に、波紋で法線を揺らす
    ApplyWeatherPBR(gCamera, surfacePosition, input.normal, albedo, roughness, metallic, N);
    roughness = max(roughness, 0.045f);
    alpha = roughness * roughness;

    float32_t3 V = normalize(gCamera.worldPosition - input.worldPosition);
    float NdotV = max(dot(N, V), 1e-4f);
    float32_t3 f0 = lerp((0.08f * gMaterial.specular).xxx, albedo, metallic);

    float32_t3 color = float32_t3(0.0f, 0.0f, 0.0f);

    // ---- 平行光源 ----
    float32_t3 sunDirection = -normalize(gDirectionalLight.direction);
    float32_t3 sun = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
    if (gMaterial.receiveShadows > 0.5f)
    {
        // 影は、ノーマルマップで曲げる前の (形そのものの) 法線で読む
        sun *= SampleShadow(gShadow, gShadowMap, gShadowSampler, input.worldPosition, normalize(input.normal), sunDirection);
    }
    color += ShadeLight(sunDirection, sun, N, V, NdotV, albedo, f0, metallic, alpha);

    // ---- ポイントライト ----
    int32_t pointLightCount = min(gDirectionalLight.pointLightCount, kMaxPointLights);
    for (int32_t i = 0; i < pointLightCount; ++i)
    {
        PointLight light = gDirectionalLight.pointLights[i];
        float32_t3 toLight = light.position - input.worldPosition;
        float distance = length(toLight);
        float32_t3 L = distance > 0.0001f ? toLight / distance : N;
        float32_t3 radiance = light.color.rgb * light.intensity * PointLightFactor(light, distance);
        if (gMaterial.receiveShadows > 0.5f)
        {
            radiance *= SamplePointShadow(gLocalShadow, gPointShadowMaps, gShadowSampler, i, input.worldPosition, normalize(input.normal), L, light.position);
        }
        color += ShadeLight(L, radiance, N, V, NdotV, albedo, f0, metallic, alpha);
    }

    // ---- スポットライト ----
    int32_t spotLightCount = min(gDirectionalLight.spotLightCount, kMaxSpotLights);
    for (int32_t j = 0; j < spotLightCount; ++j)
    {
        SpotLight light = gDirectionalLight.spotLights[j];
        float32_t3 toSurface = input.worldPosition - light.position;
        float distance = length(toSurface);
        float32_t3 direction = distance > 0.0001f ? toSurface / distance : light.direction;
        float attenuation = pow(saturate(-distance / light.distance + 1.0f), light.decay);
        float falloff = saturate((dot(direction, light.direction) - light.cosAngle) / (light.cosFalloffStart - light.cosAngle));
        float32_t3 radiance = light.color.rgb * light.intensity * attenuation * falloff;
        if (gMaterial.receiveShadows > 0.5f)
        {
            radiance *= SampleSpotShadow(gLocalShadow, gSpotShadowMaps, gShadowSampler, j, input.worldPosition, normalize(input.normal), -direction, distance);
        }
        color += ShadeLight(-direction, radiance, N, V, NdotV, albedo, f0, metallic, alpha);
    }

    // ---- 環境光 (IBL) ----
    float occlusion = saturate(surface.occlusion);
    float32_t3 kd = (1.0f - FresnelSchlickRoughness(f0, NdotV, roughness)) * (1.0f - metallic);
    float32_t3 irradiance = EvaluateSH(RotateEnvironment(N, gEnvironment), gEnvironment);
    color += kd * albedo * irradiance * occlusion * gEnvironment.diffuseIntensity;

    float32_t3 R = RotateEnvironment(reflect(-V, N), gEnvironment);
    float lod = roughness * max(gEnvironment.prefilterMipCount - 1.0f, 0.0f);
    float32_t3 prefiltered = gEnvironmentMap.SampleLevel(gClampSampler, R, lod).rgb;
    // 映り込みの遮蔽 (くぼみの奥には映り込みも届きにくい。Lagarde の近似)
    float specularOcclusion = saturate(pow(NdotV + occlusion, exp2(-16.0f * alpha - 1.0f)) - 1.0f + occlusion);
    color += prefiltered * EnvironmentBRDF(f0, roughness, NdotV) * specularOcclusion
        * gEnvironment.specularIntensity * gMaterial.environmentReflections;

    // ---- 自己発光 ----
    color += max(surface.emission, 0.0f);

    PixelShaderOutput output;
    output.color = float32_t4(ApplyExposureTonemap(color, gEnvironment), surface.alpha);
    return output;
}

#endif
