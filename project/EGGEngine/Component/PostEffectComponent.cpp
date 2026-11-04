#include "EGGEngine/Component/PostEffectComponent.h"

namespace EGGEngine {

    const std::vector<std::string>& PostEffectScopes() {
        static const std::vector<std::string> scopes = { "Screen", "Object" };
        return scopes;
    }

    void ReflectPostEffectSettings(PropertyVisitor& v, PostEffectSettings& s) {
        v.Bool("enabled", s.enabled);
        v.Asset("graph", s.graph, ".postfx.json");
        v.Choice("scope", s.scope, PostEffectScopes());
        v.Bool("includeChildren", s.includeChildren);
        v.Float("intensity", s.intensity, 0.01f);
        v.Int("order", s.order);
        v.Float("paramA", s.paramA, 0.01f);
        v.Float("paramB", s.paramB, 0.01f);
        v.Float("paramC", s.paramC, 0.01f);
        v.Float("paramD", s.paramD, 0.01f);
    }

    PostEffectSettings ReadPostEffectSettings(const nlohmann::json& params) {
        PostEffectSettings s;
        JsonReadVisitor reader(params);
        ReflectPostEffectSettings(reader, s);
        return s;
    }

} // namespace EGGEngine
