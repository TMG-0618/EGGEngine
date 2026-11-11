#include "PBRLighting.hlsli"

// ============================================================
// PBR (物理ベースレンダリング) : Material コンポーネントの値とマップで描く
//   ライトの計算は PBRLighting.hlsli (マテリアルグラフのシェーダーと共通)
// ============================================================

PixelShaderOutput main(VertexShaderOutput input)
{
    float32_t2 uv = PBRMaterialUV(input);
    float32_t4 base = gMaterial.baseColor * gBaseMap.Sample(gSampler, uv);

    PBRSurface surface;
    surface.baseColor = base.rgb;
    surface.alpha = base.a;

    // ---- 金属 / 粗さ ----
    surface.metallic = gMaterial.metallic;
    surface.roughness = gMaterial.roughness;
    if (gMaterial.mapFlags & kMapMetallicRoughness)
    {
        float32_t4 mr = gMetallicRoughnessMap.Sample(gSampler, uv);
        surface.roughness *= mr.g;
        surface.metallic *= mr.b;
    }

    // ---- 凹凸 ----
    surface.normalTS = float32_t3(0.0f, 0.0f, 1.0f);
    surface.hasNormal = 0;
    if (gMaterial.mapFlags & kMapNormal)
    {
        float32_t3 m = gNormalMap.Sample(gSampler, uv).xyz * 2.0f - 1.0f;
        // この接空間の B は「V が増える向き (画像の下)」。OpenGL 形式 (緑が上) のマップは緑を反転して合わせる
        if (!(gMaterial.mapFlags & kMapNormalDirectX))
        {
            m.y = -m.y;
        }
        m.xy *= gMaterial.normalStrength;
        surface.normalTS = m;
        surface.hasNormal = 1;
    }

    // ---- くぼみの暗さ ----
    surface.occlusion = 1.0f;
    if (gMaterial.mapFlags & kMapOcclusion)
    {
        surface.occlusion = lerp(1.0f, gOcclusionMap.Sample(gSampler, uv).r, gMaterial.occlusionStrength);
    }

    // ---- 自己発光 ----
    surface.emission = gMaterial.emissive;
    if (gMaterial.mapFlags & kMapEmission)
    {
        surface.emission *= gEmissionMap.Sample(gSampler, uv).rgb;
    }
    if (gMaterial.mapFlags & kEmissionFromBase)
    {
        surface.emission *= base.rgb;     // モデルの色 (テクスチャ × baseColor) のまま光る
    }

    return ShadePBR(input, surface, uv);
}
