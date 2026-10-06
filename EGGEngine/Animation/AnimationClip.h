#pragma once
// ============================================================
// AnimationClip : Position / Rotation / Scale のキーフレーム列(純粋なデータ)
//   再生は TransformAnimation コンポーネント、編集は Animation ウィンドウが行う。
//   どちらもこのクラスの Evaluate / SetKey などを共通で使う。
// ============================================================
#include <algorithm>
#include <cmath>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"

namespace EGGEngine {

    struct Keyframe {
        float time = 0.0f;                          // 秒
        Vector3 position{ 0.0f, 0.0f, 0.0f };       // ローカル
        Vector3 rotation{ 0.0f, 0.0f, 0.0f };       // 度
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
    };

    class AnimationClip {
    public:
        std::vector<Keyframe> keys;                 // 常に time 昇順

        bool Empty() const { return keys.empty(); }
        float Duration() const { return keys.empty() ? 0.0f : keys.back().time; }

        // 同じ時刻(±0.001秒)にキーがあれば上書き、無ければ挿入。キーの index を返す
        int SetKey(const Keyframe& k) {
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

        void RemoveKey(int index) {
            if (index >= 0 && index < static_cast<int>(keys.size())) keys.erase(keys.begin() + index);
        }

        void Sort() {
            std::stable_sort(keys.begin(), keys.end(),
                [](const Keyframe& a, const Keyframe& b) { return a.time < b.time; });
        }

        int FindKey(float time, float eps) const {
            for (size_t i = 0; i < keys.size(); ++i) {
                if (std::fabs(keys[i].time - time) <= eps) return static_cast<int>(i);
            }
            return -1;
        }

        // 時刻 t の姿勢を求める。範囲外は端のキーに固定。キーが無ければ false
        // smooth = true で区間内を ease-in-out(smoothstep) にする
        // ※回転はオイラー角(度)をそのまま補間する。180度を超える大回転や複数軸の同時回転は不自然になり得る
        bool Evaluate(float t, bool smooth, Keyframe& out) const {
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
            return true;
        }

        // ---------------- JSON ----------------
        static AnimationClip FromJson(const nlohmann::json& j) {
            AnimationClip clip;
            if (!j.is_array()) return clip;
            for (const auto& kj : j) {
                Keyframe k;
                k.time = kj.value("time", 0.0f);
                k.position = ReadV3(kj, "position", { 0.0f, 0.0f, 0.0f });
                k.rotation = ReadV3(kj, "rotation", { 0.0f, 0.0f, 0.0f });
                k.scale = ReadV3(kj, "scale", { 1.0f, 1.0f, 1.0f });
                clip.keys.push_back(k);
            }
            clip.Sort();
            return clip;
        }

        nlohmann::json ToJson() const {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& k : keys) {
                nlohmann::json kj = nlohmann::json::object();
                kj["time"] = k.time;
                kj["position"] = V3(k.position);
                kj["rotation"] = V3(k.rotation);
                kj["scale"] = V3(k.scale);
                arr.push_back(std::move(kj));
            }
            return arr;
        }

    private:
        static Vector3 Lerp(const Vector3& a, const Vector3& b, float u) {
            return Vector3{ a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u, a.z + (b.z - a.z) * u };
        }
        static nlohmann::json V3(const Vector3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
        static Vector3 ReadV3(const nlohmann::json& j, const char* key, Vector3 def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 3) return def;
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        }
    };

} // namespace EGGEngine