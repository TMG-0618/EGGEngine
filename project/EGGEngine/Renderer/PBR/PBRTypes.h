#pragma once
// ============================================================
// PBR (物理ベースレンダリング) で GPU に渡すデータ
//   シェーダ (EngineResources/Shaders/PBR.PS.hlsl / PBRCommon.hlsli) の構造体と 1:1 なので、並びを変えないこと
// ============================================================
#include <cmath>
#include <cstdint>
#include <vector>
#include <d3d12.h>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine::PBR {

    // 使うテクスチャ (MaterialConstants::mapFlags)
    enum MapFlag : int32_t {
        kMapNormal = 1 << 1,
        kMapMetallicRoughness = 1 << 2,
        kMapOcclusion = 1 << 3,
        kMapEmission = 1 << 4,
        kMapNormalDirectX = 1 << 5,     // ノーマルマップの緑が「下向き」(DirectX 形式)
        kEmissionFromBase = 1 << 6,     // 発光 × 下地の色 (モデルの色・テクスチャのまま光らせる)
    };

    // シェーダの PBRMaterial (b0)
    struct MaterialConstants {
        Vector4 baseColor = { 1.0f, 1.0f, 1.0f, 1.0f };   // リニア
        Matrix4x4 uvTransform = Matrix4x4::MakeIdentity();
        Vector3 emissive = { 0.0f, 0.0f, 0.0f };          // 色 × 強さ (リニア)
        float metallic = 0.0f;
        float roughness = 0.5f;
        float normalStrength = 1.0f;
        float occlusionStrength = 1.0f;
        float specular = 0.5f;
        float environmentReflections = 1.0f;
        int32_t mapFlags = 0;
        float receiveShadows = 1.0f;        // 1 : 影を受ける
        float padding = 0.0f;
    };
    static_assert(sizeof(MaterialConstants) == 128, "PBR.PS.hlsl の PBRMaterial と大きさを合わせること");

    // シェーダの EnvironmentConstants (PBR : b3 / Skybox : b1)
    struct EnvironmentConstants {
        float sh[9][4] = {};                // 拡散光の SH 係数 (rgb + 未使用)
        float diffuseIntensity = 1.0f;
        float specularIntensity = 1.0f;
        float prefilterMipCount = 1.0f;
        float exposure = 1.0f;              // 2^EV
        int32_t tonemap = 0;                // 0 : なし, 1 : ACES, 2 : Neutral, 3 : Reinhard
        float rotationSin = 0.0f;
        float rotationCos = 1.0f;
        float skyboxIntensity = 1.0f;
    };
    static_assert(sizeof(EnvironmentConstants) == 176, "PBRCommon.hlsli の EnvironmentConstants と大きさを合わせること");

    // マテリアルグラフのシェーダーの PSO (MaterialGraphLibrary が持つ)。[0] = シーンの画面 (sRGB)、[1] = HDR の描画先
    //   [ ][ブレンドモード (Model::BlendMode)]。nullptr の所 (まだコンパイルできていないなど) は、いつもの PBR で描く
    struct CustomPipelines {
        static constexpr int kMaxBlendModes = 8;
        ID3D12PipelineState* pipelines[2][kMaxBlendModes] = {};
    };

    // PBR で描くときの、オブジェクトごとの設定 (Model::DrawPBR に渡す)
    struct DrawParams {
        D3D12_GPU_VIRTUAL_ADDRESS material = 0;           // MaterialConstants が入った定数バッファ
        // テクスチャ。ptr == 0 なら : baseMap はモデル自身のテクスチャ、それ以外は白 (mapFlags で使わない)
        D3D12_GPU_DESCRIPTOR_HANDLE baseMap{};
        D3D12_GPU_DESCRIPTOR_HANDLE normalMap{};
        D3D12_GPU_DESCRIPTOR_HANDLE metallicRoughnessMap{};
        D3D12_GPU_DESCRIPTOR_HANDLE occlusionMap{};
        D3D12_GPU_DESCRIPTOR_HANDLE emissionMap{};
        // Imported meshes may each have their own material and base texture.
        std::vector<D3D12_GPU_VIRTUAL_ADDRESS> meshMaterials;
        std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> meshBaseMaps;
        // ---- マテリアルグラフ (Material の graph。使わないなら custom = nullptr) ----
        const CustomPipelines* custom = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS customConstants = 0;     // グラフの値 (b6)
        D3D12_GPU_DESCRIPTOR_HANDLE customMaps[4]{};        // グラフの画像 (t1〜t4。ptr == 0 なら白)
        // Material の baseColor の α が 1 より小さい : モデルのブレンドモードが「なし」でも通常の α ブレンドで描き、
        // 半透明の物として後から (奥から順に) 描く。ボクセル化したモデルも、これで半透明にできる
        bool translucent = false;
    };

    // PBR のルートシグネチャの番号 (0〜5 は Object3D と同じ並び)
    enum RootParameter : UINT {
        kRootMaterial = 0,          // PS b0
        kRootWorld = 1,             // VS b0
        kRootBaseMap = 2,           // PS t0
        kRootLight = 3,             // PS b1
        kRootViewProjection = 4,    // VS b1
        kRootCamera = 5,            // PS b2
        kRootNormalMap = 6,         // PS t1
        kRootMetallicRoughnessMap = 7,  // PS t2
        kRootOcclusionMap = 8,      // PS t3
        kRootEmissionMap = 9,       // PS t4
        kRootEnvironmentMap = 10,   // PS t5 (キューブマップ)
        kRootEnvironment = 11,      // PS b3
        kRootShadowMap = 12,        // PS t6 (シャドウマップ)
        kRootShadow = 13,           // PS b4 (影の設定)
        kRootSpotShadowMaps = 14,   // PS t7 (スポットライトの影)
        kRootPointShadowMaps = 15,  // PS t8 (ポイントライトの影)
        kRootLocalShadow = 16,      // PS b5 (ポイント / スポットの影の設定)
        kRootGraph = 17,            // PS b6 (マテリアルグラフの値。グラフのシェーダーだけが使う)
    };

    // sRGB (エディタの色) → リニア
    inline float SrgbToLinear(float c) {
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

} // namespace EGGEngine::PBR
