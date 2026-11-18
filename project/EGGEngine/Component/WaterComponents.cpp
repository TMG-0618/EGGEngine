#include "EGGEngine/Component/WaterComponents.h"

#include <algorithm>

namespace EGGEngine {

    void ReflectWaterSettings(PropertyVisitor& v, WaterSettings& s) {
        v.Bool("enabled", s.enabled);
        v.Vec3("size", s.size, 0.1f);
        v.Int("gridResolution", s.gridResolution);
        v.Label("波");
        v.Float("waveHeight", s.waveHeight, 0.01f);
        v.Float("waveLength", s.waveLength, 0.05f);
        v.Float("waveSpeed", s.waveSpeed, 0.01f);
        v.Float("windDirection", s.windDirection, 0.5f);
        v.Float("choppiness", s.choppiness, 0.01f);
        v.Float("detailStrength", s.detailStrength, 0.01f);
        v.Float("edgeFade", s.edgeFade, 0.05f);
        v.Label("見た目");
        v.Color("shallowColor", s.shallowColor);
        v.Color("deepColor", s.deepColor);
        v.Float("clarity", s.clarity, 0.05f);
        v.Float("roughness", s.roughness, 0.005f);
        v.Float("reflection", s.reflection, 0.01f);
        v.Color("skyColor", s.skyColor);
        v.Color("foamColor", s.foamColor);
        v.Float("shoreFoam", s.shoreFoam, 0.01f);
        v.Float("crestFoam", s.crestFoam, 0.01f);
        v.Label("歩いた跡の波");
        v.Bool("interactive", s.interactive);
        v.String("interactTag", s.interactTag);
        v.ObjectRef("rippleCenter", s.rippleCenter);
        v.Float("rippleArea", s.rippleArea, 0.1f);
        v.Int("rippleResolution", s.rippleResolution);
        v.Float("rippleStrength", s.rippleStrength, 0.01f);
        v.Float("rippleSpeed", s.rippleSpeed, 0.01f);
        v.Float("rippleDecay", s.rippleDecay, 0.01f);
        v.Label("しぶき");
        v.Bool("splashes", s.splashes);
        v.Float("splashStrength", s.splashStrength, 0.01f);
        v.Float("splashSize", s.splashSize, 0.001f);
        v.Color("splashColor", s.splashColor);
        v.Float("walkSplash", s.walkSplash, 0.01f);

        // 設定側での検証 (シェーダでは例外的な処理をしない)
        s.size.x = (std::max)(s.size.x, 0.1f);
        s.size.y = (std::max)(s.size.y, 0.01f);
        s.size.z = (std::max)(s.size.z, 0.1f);
        s.gridResolution = std::clamp(s.gridResolution, 4, 512);
        s.waveHeight = (std::max)(s.waveHeight, 0.0f);
        s.waveLength = (std::max)(s.waveLength, 0.1f);
        s.waveSpeed = (std::max)(s.waveSpeed, 0.0f);
        s.choppiness = std::clamp(s.choppiness, 0.0f, 1.0f);
        s.detailStrength = (std::max)(s.detailStrength, 0.0f);
        s.edgeFade = (std::max)(s.edgeFade, 0.0f);
        s.clarity = (std::max)(s.clarity, 0.01f);
        s.roughness = std::clamp(s.roughness, 0.01f, 1.0f);
        s.reflection = (std::max)(s.reflection, 0.0f);
        s.shoreFoam = (std::max)(s.shoreFoam, 0.0f);
        s.crestFoam = std::clamp(s.crestFoam, 0.0f, 1.0f);
        s.rippleArea = (std::max)(s.rippleArea, 1.0f);
        s.rippleResolution = std::clamp(s.rippleResolution, 16, 256);
        s.rippleStrength = (std::max)(s.rippleStrength, 0.0f);
        s.rippleSpeed = std::clamp(s.rippleSpeed, 0.1f, 20.0f);
        s.rippleDecay = (std::max)(s.rippleDecay, 0.0f);
        s.splashStrength = (std::max)(s.splashStrength, 0.0f);
        s.splashSize = std::clamp(s.splashSize, 0.002f, 0.5f);
        s.walkSplash = (std::max)(s.walkSplash, 0.0f);
    }

    WaterSettings ReadWaterSettings(const nlohmann::json& params) {
        WaterSettings s;
        JsonReadVisitor reader(params);
        ReflectWaterSettings(reader, s);
        return s;
    }

} // namespace EGGEngine
