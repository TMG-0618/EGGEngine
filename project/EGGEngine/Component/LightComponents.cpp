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
        if (s.intensity < 0.0f) s.intensity = 0.0f;
        if (s.radius < 0.01f) s.radius = 0.01f;
        if (s.decay < 0.0f) s.decay = 0.0f;
    }

    PointLightSettings ReadPointLightSettings(const nlohmann::json& params) {
        PointLightSettings s;
        JsonReadVisitor reader(params);
        ReflectPointLightSettings(reader, s);
        return s;
    }

} // namespace EGGEngine
