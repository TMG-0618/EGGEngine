#include "EGGEngine/Component/MaterialComponent.h"

#include <cmath>

namespace EGGEngine {

    namespace {
        // マップに使える画像 (TextureManager が WIC で読める形式)
        constexpr const char* kMapExtensions = ".png;.jpg;.jpeg;.bmp;.dds";

        // リニアの値 → sRGB (プリセットは測った反射率 = リニアで持ち、エディタの色 = sRGB に直して入れる)
        float LinearToSrgb(float c) {
            c = c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
            return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
        }

        struct Preset {
            const char* name;
            float color[3];     // リニア (金属は正面から見たときの反射率 F0、非金属は下地の色)
            float metallic;
            float roughness;
        };
        constexpr Preset kPresets[] = {
            { "Iron (鉄)",          { 0.560f, 0.570f, 0.580f }, 1.0f, 0.45f },
            { "Steel (磨いた鋼)",   { 0.630f, 0.620f, 0.600f }, 1.0f, 0.25f },
            { "Silver (銀)",        { 0.972f, 0.960f, 0.915f }, 1.0f, 0.15f },
            { "Gold (金)",          { 1.000f, 0.766f, 0.336f }, 1.0f, 0.20f },
            { "Copper (銅)",        { 0.955f, 0.638f, 0.538f }, 1.0f, 0.25f },
            { "Aluminium (アルミ)", { 0.913f, 0.922f, 0.924f }, 1.0f, 0.30f },
            { "Chrome (クローム)",  { 0.550f, 0.556f, 0.554f }, 1.0f, 0.05f },
            { "Plastic (プラスチック)", { 0.60f, 0.60f, 0.60f }, 0.0f, 0.40f },
            { "Rubber (ゴム)",      { 0.02f, 0.02f, 0.02f }, 0.0f, 0.90f },
            { "Ceramic (陶器)",     { 0.80f, 0.80f, 0.78f }, 0.0f, 0.10f },
            { "Concrete (コンクリート)", { 0.40f, 0.39f, 0.37f }, 0.0f, 0.85f },
        };
    } // namespace

    const std::vector<std::string>& MaterialPresets() {
        static const std::vector<std::string> names = [] {
            std::vector<std::string> list = { "-" };
            for (const Preset& p : kPresets) list.push_back(p.name);
            return list;
        }();
        return names;
    }

    bool ApplyMaterialPreset(const std::string& preset, MaterialSettings& s) {
        for (const Preset& p : kPresets) {
            if (preset != p.name) continue;
            s.baseColor = { LinearToSrgb(p.color[0]), LinearToSrgb(p.color[1]), LinearToSrgb(p.color[2]), s.baseColor.w };
            s.metallic = p.metallic;
            s.roughness = p.roughness;
            return true;
        }
        return false;
    }

    void ReflectMaterialSettings(PropertyVisitor& v, MaterialSettings& s) {
        // プリセットは「選んだ瞬間に値を入れる」ボタンの代わり。入れたら "-" に戻す
        v.Choice("applyPreset", s.applyPreset, MaterialPresets());
        if (s.applyPreset != "-") {
            ApplyMaterialPreset(s.applyPreset, s);
            s.applyPreset = "-";
        }
        v.Asset("graph", s.graph, ".matgraph.json");
        v.Color("baseColor", s.baseColor);
        v.Asset("baseMap", s.baseMap, kMapExtensions);
        v.Float("metallic", s.metallic, 0.01f);
        v.Float("roughness", s.roughness, 0.01f);
        v.Asset("metallicRoughnessMap", s.metallicRoughnessMap, kMapExtensions);
        v.Asset("normalMap", s.normalMap, kMapExtensions);
        v.Float("normalStrength", s.normalStrength, 0.01f);
        static const std::vector<std::string> kNormalFormats = { "OpenGL", "DirectX" };
        v.Choice("normalMapFormat", s.normalMapFormat, kNormalFormats);
        v.Asset("occlusionMap", s.occlusionMap, kMapExtensions);
        v.Float("occlusionStrength", s.occlusionStrength, 0.01f);
        v.Color("emissionColor", s.emissionColor);
        v.Float("emissionIntensity", s.emissionIntensity, 0.05f);
        v.Asset("emissionMap", s.emissionMap, kMapExtensions);
        v.Bool("emissionFromModel", s.emissionFromModel);
        if (v.ShowsUI()) v.Label("emissionFromModel : モデルの色 (テクスチャ) のまま光らせる。emissionColor は白にして、強さは emissionIntensity で");
        v.Float("tilingX", s.tilingX, 0.01f);
        v.Float("tilingY", s.tilingY, 0.01f);
        v.Float("offsetX", s.offsetX, 0.01f);
        v.Float("offsetY", s.offsetY, 0.01f);
        v.Float("specular", s.specular, 0.01f);
        v.Float("environmentReflections", s.environmentReflections, 0.01f);
        v.Bool("useModelMaterial", s.useModelMaterial);
        if (v.ShowsUI()) v.Label("useModelMaterial : Blender で付けた材質 (MTL の色・発光・粗さ・金属) をメッシュごとに使う。roughness / metallic は最低限の光沢");

        // 設定側での検証 (シェーダでは例外的な処理をしない)
        auto clamp = [](float& value, float lo, float hi) { value = value < lo ? lo : (value > hi ? hi : value); };
        clamp(s.metallic, 0.0f, 1.0f);
        clamp(s.roughness, 0.0f, 1.0f);
        clamp(s.normalStrength, 0.0f, 4.0f);
        clamp(s.occlusionStrength, 0.0f, 1.0f);
        clamp(s.specular, 0.0f, 1.0f);
        if (s.emissionIntensity < 0.0f) s.emissionIntensity = 0.0f;
        if (s.environmentReflections < 0.0f) s.environmentReflections = 0.0f;
        if (std::fabs(s.tilingX) < 0.001f) s.tilingX = 0.001f;
        if (std::fabs(s.tilingY) < 0.001f) s.tilingY = 0.001f;
    }

    MaterialSettings ReadMaterialSettings(const nlohmann::json& params) {
        MaterialSettings s;
        JsonReadVisitor reader(params);
        ReflectMaterialSettings(reader, s);
        return s;
    }

} // namespace EGGEngine
