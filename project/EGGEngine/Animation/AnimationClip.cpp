#include "EGGEngine/Animation/AnimationClip.h"

namespace EGGEngine {

    int AnimationClip::SetKey(const Keyframe& k) {
        constexpr float kEps = 1e-3f;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (std::fabs(keys[i].time - k.time) < kEps) {
                const float keepTime = keys[i].time;
                keys[i] = k;
                keys[i].time = keepTime;
                return static_cast<int>(i);
            }
        }
        auto it = std::upper_bound(keys.begin(), keys.end(), k.time,
            [](float t, const Keyframe& a) { return t < a.time; });
        it = keys.insert(it, k);
        return static_cast<int>(it - keys.begin());
    }

    void AnimationClip::Sort() {
        std::stable_sort(keys.begin(), keys.end(),
            [](const Keyframe& a, const Keyframe& b) { return a.time < b.time; });
    }

    int AnimationClip::FindKey(float time, float eps) const {
        for (size_t i = 0; i < keys.size(); ++i) {
            if (std::fabs(keys[i].time - time) <= eps) return static_cast<int>(i);
        }
        return -1;
    }

    bool AnimationClip::Evaluate(float t, bool smooth, Keyframe& out) const {
        if (keys.empty()) return false;
        if (t <= keys.front().time) { out = keys.front(); return true; }
        if (t >= keys.back().time) { out = keys.back(); return true; }

        size_t i = 1;
        while (keys[i].time < t) ++i;
        const Keyframe& a = keys[i - 1];
        const Keyframe& b = keys[i];

        const float span = b.time - a.time;
        float u = span > 1e-6f ? (t - a.time) / span : 1.0f;
        if (smooth) u = u * u * (3.0f - 2.0f * u);

        out.time = t;
        out.position = Lerp(a.position, b.position, u);
        out.rotation = Lerp(a.rotation, b.rotation, u);
        out.scale = Lerp(a.scale, b.scale, u);
        // 関節の角度: 片方のキーにしか無ければ、ある方の値をそのまま使う
        out.hasJoint = a.hasJoint || b.hasJoint;
        if (a.hasJoint && b.hasJoint) out.joint = Lerp(a.joint, b.joint, u);
        else out.joint = a.hasJoint ? a.joint : b.joint;
        return true;
    }

    AnimationClip AnimationClip::FromJson(const nlohmann::json& j) {
        AnimationClip clip;
        if (!j.is_array()) return clip;
        for (const auto& kj : j) {
            Keyframe k;
            k.time = kj.value("time", 0.0f);
            k.position = ReadV3(kj, "position", { 0.0f, 0.0f, 0.0f });
            k.rotation = ReadV3(kj, "rotation", { 0.0f, 0.0f, 0.0f });
            k.scale = ReadV3(kj, "scale", { 1.0f, 1.0f, 1.0f });
            k.hasJoint = kj.contains("joint");
            k.joint = ReadV3(kj, "joint", { 0.0f, 0.0f, 0.0f });
            clip.keys.push_back(k);
        }
        clip.Sort();
        return clip;
    }

    nlohmann::json AnimationClip::ToJson() const {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& k : keys) {
            nlohmann::json kj = nlohmann::json::object();
            kj["time"] = k.time;
            kj["position"] = V3(k.position);
            kj["rotation"] = V3(k.rotation);
            kj["scale"] = V3(k.scale);
            if (k.hasJoint) kj["joint"] = V3(k.joint);
            arr.push_back(std::move(kj));
        }
        return arr;
    }

    Vector3 AnimationClip::ReadV3(const nlohmann::json& j, const char* key, Vector3 def) {
        auto it = j.find(key);
        if (it == j.end() || !it->is_array() || it->size() != 3) return def;
        return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
    }

} // namespace EGGEngine
