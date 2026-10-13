#pragma once
// ============================================================
// AnimationClip : Position / Rotation / Scale / 関節の角度 のキーフレーム列(純粋なデータ)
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
        bool hasJoint = false;                      // 関節 (Joint) の角度を持っているキーか
        Vector3 joint{ 0.0f, 0.0f, 0.0f };          // 関節の角度 (度)
    };

    class AnimationClip {
    public:
        std::vector<Keyframe> keys;                 // 常に time 昇順

        bool Empty() const { return keys.empty(); }
        float Duration() const { return keys.empty() ? 0.0f : keys.back().time; }

        // 同じ時刻(±0.001秒)にキーがあれば上書き、無ければ挿入。キーの index を返す
        int SetKey(const Keyframe& k);

        void RemoveKey(int index) {
            if (index >= 0 && index < static_cast<int>(keys.size())) keys.erase(keys.begin() + index);
        }

        void Sort();

        int FindKey(float time, float eps) const;

        // 時刻 t の姿勢を求める。範囲外は端のキーに固定。キーが無ければ false
        // smooth = true で区間内を ease-in-out(smoothstep) にする
        // ※回転はオイラー角(度)をそのまま補間する。180度を超える大回転や複数軸の同時回転は不自然になり得る
        bool Evaluate(float t, bool smooth, Keyframe& out) const;

        // ---------------- JSON ----------------
        static AnimationClip FromJson(const nlohmann::json& j);

        nlohmann::json ToJson() const;

    private:
        static Vector3 Lerp(const Vector3& a, const Vector3& b, float u) {
            return Vector3{ a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u, a.z + (b.z - a.z) * u };
        }
        static nlohmann::json V3(const Vector3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
        static Vector3 ReadV3(const nlohmann::json& j, const char* key, Vector3 def);
    };

} // namespace EGGEngine