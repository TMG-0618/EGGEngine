#include "EGGEngine/Component/LightComponents.h"
#include "EGGEngine/Component/PropertyVisitor.h"

namespace EGGEngine {

    const std::vector<std::string>& PointLightAttenuations() {
        static const std::vector<std::string> a = { "Radius", "InverseSquare" };
        return a;
    }

    void ReflectPointLightSettings(PropertyVisitor& v, PointLightSettings& s) {
        v.Bool("enabled", s.enabled);
        v.Color("color", s.color);
        v.Float("intensity", s.intensity, 0.05f);
        v.Choice("attenuation", s.attenuation, PointLightAttenuations());
        v.Float("radius", s.radius, 0.05f);
        v.Float("decay", s.decay, 0.05f);
        v.Bool("shadows", s.shadows);
        if (s.intensity < 0.0f) s.intensity = 0.0f;
        if (s.radius < 0.01f) s.radius = 0.01f;
        if (s.decay < 0.0f) s.decay = 0.0f;
    }

    void ReflectSpotLightSettings(PropertyVisitor& v, SpotLightSettings& s) {
        v.Bool("enabled", s.enabled);
        v.Color("color", s.color);
        v.Float("intensity", s.intensity, 0.05f);
        v.Vec3("direction", s.direction, 0.02f);
        v.Float("distance", s.distance, 0.05f);
        v.Float("decay", s.decay, 0.05f);
        v.Float("angle", s.angle, 0.2f);
        v.Float("falloffStart", s.falloffStart, 0.2f);
        v.Bool("shadows", s.shadows);
        // 設定側での検証 (シェーダでは例外的な処理をしない)
        if (s.intensity < 0.0f) s.intensity = 0.0f;
        if (s.distance < 0.01f) s.distance = 0.01f;
        if (s.decay < 0.0f) s.decay = 0.0f;
        if (s.angle < 0.1f) s.angle = 0.1f;
        if (s.angle > 89.9f) s.angle = 89.9f;
        if (s.falloffStart < 0.0f) s.falloffStart = 0.0f;
        if (s.falloffStart > s.angle - 0.05f) s.falloffStart = (s.angle - 0.05f > 0.0f) ? s.angle - 0.05f : 0.0f;
    }

    SpotLightSettings ReadSpotLightSettings(const nlohmann::json& params) {
        SpotLightSettings s;
        JsonReadVisitor reader(params);
        ReflectSpotLightSettings(reader, s);
        return s;
    }

    PointLightSettings ReadPointLightSettings(const nlohmann::json& params) {
        PointLightSettings s;
        JsonReadVisitor reader(params);
        ReflectPointLightSettings(reader, s);
        return s;
    }

} // namespace EGGEngine
