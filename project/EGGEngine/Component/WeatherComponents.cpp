#include "EGGEngine/Component/WeatherComponents.h"

#include <algorithm>

namespace EGGEngine {

    void ReflectRainSettings(PropertyVisitor& v, RainSettings& s) {
        v.Bool("enabled", s.enabled);
        v.Float("intensity", s.intensity, 0.01f);
        v.Label("雨粒");
        v.Int("maxDrops", s.maxDrops);
        v.Bool("followCamera", s.followCamera);
        v.Vec3("areaSize", s.areaSize, 0.1f);
        v.Float("fallSpeed", s.fallSpeed, 0.1f);
        v.Vec3("wind", s.wind, 0.05f);
        v.Float("dropLength", s.dropLength, 0.01f);
        v.Float("dropWidth", s.dropWidth, 0.001f);
        v.Color("color", s.color);
        v.Float("brightness", s.brightness, 0.01f);
        v.Float("nearFade", s.nearFade, 0.01f);
        v.Label("濡れ・波紋");
        v.Float("wetness", s.wetness, 0.01f);
        v.Float("wetSpeed", s.wetSpeed, 0.01f);
        v.Float("drySpeed", s.drySpeed, 0.01f);
        v.Float("darkening", s.darkening, 0.01f);
        v.Float("ripples", s.ripples, 0.01f);
        v.Float("rippleSize", s.rippleSize, 0.01f);
        v.Color("reflectionColor", s.reflectionColor);

        // 設定側での検証 (シェーダでは例外的な処理をしない)
        s.intensity = std::clamp(s.intensity, 0.0f, 1.0f);
        s.maxDrops = std::clamp(s.maxDrops, 0, 200000);
        s.areaSize.x = (std::max)(s.areaSize.x, 0.5f);
        s.areaSize.y = (std::max)(s.areaSize.y, 0.5f);
        s.areaSize.z = (std::max)(s.areaSize.z, 0.5f);
        s.fallSpeed = (std::max)(s.fallSpeed, 0.1f);
        s.dropLength = (std::max)(s.dropLength, 0.0f);
        s.dropWidth = (std::max)(s.dropWidth, 0.0005f);
        s.brightness = (std::max)(s.brightness, 0.0f);
        s.nearFade = (std::max)(s.nearFade, 0.0f);
        s.wetness = std::clamp(s.wetness, 0.0f, 1.0f);
        s.wetSpeed = (std::max)(s.wetSpeed, 0.0f);
        s.drySpeed = (std::max)(s.drySpeed, 0.0f);
        s.darkening = std::clamp(s.darkening, 0.0f, 1.0f);
        s.ripples = (std::max)(s.ripples, 0.0f);
        s.rippleSize = (std::max)(s.rippleSize, 0.05f);
    }

    RainSettings ReadRainSettings(const nlohmann::json& params) {
        RainSettings s;
        JsonReadVisitor reader(params);
        ReflectRainSettings(reader, s);
        return s;
    }

    // ============================================================
    // Puddle
    // ============================================================
    void ReflectPuddleSettings(PropertyVisitor& v, PuddleSettings& s) {
        v.Bool("enabled", s.enabled);
        v.Json("points", s.points);     // 形の制御点 (Inspector の下の「形の点」と、Game View で動かす)
        v.Float("edgeSoftness", s.edgeSoftness, 0.005f);
        v.Float("rimWidth", s.rimWidth, 0.01f);
        v.Float("heightRange", s.heightRange, 0.01f);
        v.Float("darkening", s.darkening, 0.01f);
        v.Color("waterColor", s.waterColor);
        v.Float("ripples", s.ripples, 0.01f);
        v.Label("地形に合わせる");
        v.ObjectRef("ground", s.ground);
        v.Bool("alignToSlope", s.alignToSlope);

        if (!s.points.is_array()) s.points = nlohmann::json::array();
        s.edgeSoftness = (std::max)(s.edgeSoftness, 0.001f);
        s.rimWidth = (std::max)(s.rimWidth, 0.0f);
        s.heightRange = (std::max)(s.heightRange, 0.01f);
        s.darkening = std::clamp(s.darkening, 0.0f, 1.0f);
        s.ripples = (std::max)(s.ripples, 0.0f);
    }

    PuddleSettings ReadPuddleSettings(const nlohmann::json& params) {
        PuddleSettings s;
        JsonReadVisitor reader(params);
        ReflectPuddleSettings(reader, s);
        return s;
    }

    namespace PuddleShape {

        std::vector<Vector3> ReadPoints(const nlohmann::json& j) {
            std::vector<Vector3> points;
            if (!j.is_array()) return points;
            for (const auto& p : j) {
                if (!p.is_array() || p.size() < 3 || !p[0].is_number() || !p[2].is_number()) continue;
                points.push_back(Vector3{ p[0].get<float>(), 0.0f, p[2].get<float>() });
            }
            return points;
        }

        nlohmann::json WritePoints(const std::vector<Vector3>& points) {
            nlohmann::json j = nlohmann::json::array();
            for (const Vector3& p : points) j.push_back(nlohmann::json::array({ p.x, 0.0f, p.z }));
            return j;
        }

        std::vector<Vector3> SampleOutline(const std::vector<Vector3>& points, int count) {
            std::vector<Vector3> out;
            const int n = static_cast<int>(points.size());
            if (n < 3 || count < 3) return out;
            out.reserve(static_cast<size_t>(count));
            auto at = [&](int i) -> const Vector3& { return points[static_cast<size_t>(((i % n) + n) % n)]; };
            for (int k = 0; k < count; ++k) {
                // 輪の全体 (0〜n) を count 等分した所。セグメント i の中の t
                const float u = static_cast<float>(k) * static_cast<float>(n) / static_cast<float>(count);
                const int i = static_cast<int>(u);
                const float t = u - static_cast<float>(i);
                const Vector3& p0 = at(i - 1);
                const Vector3& p1 = at(i);
                const Vector3& p2 = at(i + 1);
                const Vector3& p3 = at(i + 2);
                // Catmull-Rom (制御点を通る、なめらかな線)
                const float t2 = t * t, t3 = t2 * t;
                const float x = 0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t + (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 + (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
                const float z = 0.5f * ((2.0f * p1.z) + (-p0.z + p2.z) * t + (2.0f * p0.z - 5.0f * p1.z + 4.0f * p2.z - p3.z) * t2 + (-p0.z + 3.0f * p1.z - 3.0f * p2.z + p3.z) * t3);
                out.push_back(Vector3{ x, 0.0f, z });
            }
            return out;
        }

    } // namespace PuddleShape

} // namespace EGGEngine
