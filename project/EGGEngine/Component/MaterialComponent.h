#pragma once
// ============================================================
// Material : PBR (物理ベースレンダリング) のマテリアル
//
//   付けたオブジェクトのモデルを、メタリック / ラフネスの PBR で描く (付けていない物は今まで通り)。
//     ・baseColor        : 下地の色 (sRGB。モデル自身の色・テクスチャにも掛かる)
//     ・metallic          : 0 = 非金属 (プラスチック・木・石など)、1 = 金属。中間はほぼ使わない
//     ・roughness         : 0 = 鏡のようにツルツル、1 = ザラザラ (映り込みがぼける)
//     ・各マップ           : baseMap (色)、metallicRoughnessMap (G = 粗さ、B = 金属。glTF と同じ)、
//                           normalMap (凹凸)、occlusionMap (くぼみの暗さ、R)、emissionMap (光る所)
//     ・applyPreset       : 鉄・銀・金・銅・アルミ・クロームなどの値を入れる (入れた後は自由に調整してよい)
//     ・graph             : マテリアルグラフ (resources/materials/*.matgraph.json)。入れると、ノードで作った質感で描く
//                           (下地の色・金属・粗さ・発光などはグラフが決める。baseColor はグラフの「モデルの色」ノードに掛かる。
//                            tiling / offset・specular・environmentReflections と、影を受けるかは、ここの値のまま)。
//                           エディタの「Material Graph」ウィンドウで、選んでいるオブジェクトのグラフを作る・いじる
//   環境の映り込み・環境光・露出・トーンマップは、シーンの Environment (Inspector の上の方) で設定する
//
//     ・useModelMaterial  : モデル (OBJ の MTL) の材質をメッシュごとに使う。Blender で付けた見た目に近づける
//                           Kd をリニアの色として / Ke を発光として / Ns を粗さ、Ka・illum を金属度として読む。
//                           ここの roughness・metallic は「最低限の光沢」: モデルの値の方がツルツル・金属なら、モデルの値のまま
//
//   コードから : material->SetMetallic(1.0f); material->SetRoughness(0.2f); material->SetEmission({1,0.5f,0,1}, 4.0f); など
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    struct MaterialSettings {
        std::string applyPreset = "-";                  // 選ぶと値を入れて "-" に戻る (保存はしない扱い)
        std::string graph;                              // マテリアルグラフ (空 = 下の値・マップで描く)
        Vector4 baseColor{ 1.0f, 1.0f, 1.0f, 1.0f };   // sRGB。a = 不透明度 (半透明はモデルのブレンドモードが要る)
        std::string baseMap;                            // 空 = モデル自身のテクスチャ
        float metallic = 0.0f;
        float roughness = 0.5f;
        std::string metallicRoughnessMap;
        std::string normalMap;
        float normalStrength = 1.0f;
        std::string normalMapFormat = "OpenGL";         // OpenGL (Blender・glTF・Substance の標準) / DirectX (緑が逆)
        std::string occlusionMap;
        float occlusionStrength = 1.0f;
        Vector4 emissionColor{ 0.0f, 0.0f, 0.0f, 1.0f };   // sRGB
        float emissionIntensity = 1.0f;
        std::string emissionMap;
        bool emissionFromModel = false;                 // 発光の色に、モデル自身の色 (テクスチャ × baseColor) を掛ける
        float tilingX = 1.0f, tilingY = 1.0f;           // テクスチャのくり返し
        float offsetX = 0.0f, offsetY = 0.0f;           // テクスチャのずらし
        float specular = 0.5f;                          // 非金属の反射の強さ (0.5 = 一般的な素材。水 0.25、宝石 0.8〜)
        float environmentReflections = 1.0f;            // 環境の映り込みの強さ (このオブジェクトだけ)
        bool useModelMaterial = false;                  // モデル (MTL) の色・発光・粗さ・金属度をメッシュごとに使う (上の説明)
    };

    const std::vector<std::string>& MaterialPresets();
    /// <summary>プリセット (鉄・銀など) の色・金属・粗さを入れる。知らない名前なら何もしない</summary>
    bool ApplyMaterialPreset(const std::string& preset, MaterialSettings& s);
    void ReflectMaterialSettings(PropertyVisitor& v, MaterialSettings& s);
    MaterialSettings ReadMaterialSettings(const nlohmann::json& params);

    class MaterialComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectMaterialSettings(v, settings_); }

        MaterialSettings& Settings() { return settings_; }
        const MaterialSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void SetBaseColor(const Vector4& srgb) { settings_.baseColor = srgb; }
        void SetMetallic(float metallic) { settings_.metallic = metallic < 0.0f ? 0.0f : (metallic > 1.0f ? 1.0f : metallic); }
        void SetRoughness(float roughness) { settings_.roughness = roughness < 0.0f ? 0.0f : (roughness > 1.0f ? 1.0f : roughness); }
        void SetEmission(const Vector4& srgb, float intensity) { settings_.emissionColor = srgb; settings_.emissionIntensity = intensity < 0.0f ? 0.0f : intensity; }
        void ApplyPreset(const std::string& preset) { ApplyMaterialPreset(preset, settings_); }

    private:
        MaterialSettings settings_;
    };

} // namespace EGGEngine
