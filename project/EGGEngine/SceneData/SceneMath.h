#pragma once
// ============================================================
// SceneMath : SceneData のオブジェクトから行列・座標を求めるヘルパー
//   GPU 側(WorldTransform)の状態には依存せず、SceneData だけから毎回求めるので常に最新。
//   GameObject / コンポーネント / マネージャ / エディタのすべてが共通で使う。
// ============================================================
#include <cmath>
#include "SceneData.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

    constexpr float kDegToRad = 3.14159265358979f / 180.0f;
    constexpr float kRadToDeg = 180.0f / 3.14159265358979f;

    inline Vector3 ToRadians(const Vector3& deg) {
        return Vector3{ deg.x * kDegToRad, deg.y * kDegToRad, deg.z * kDegToRad };
    }

    // ★自分のローカル行列のみ(親は含まない)。WorldTransform と同じ式で作ること。親込みは ComputeWorldMatrix を使う
    inline Matrix4x4 MakeWorldMatrix(const SceneObjectData& o) {
        return Matrix4x4::MakeAffinMatrix(o.scale, ToRadians(o.rotate), o.translate);
    }

    // 親を辿ったワールド行列。WorldTransform と同じ「ローカル × 親ワールド」の順で掛ける
    inline Matrix4x4 ComputeWorldMatrix(const SceneData& data, const SceneObjectData& o) {
        Matrix4x4 m = MakeWorldMatrix(o);
        const SceneObjectData* cur = &o;
        for (int guard = 0; guard < 64 && cur->parentId != 0; ++guard) {
            cur = data.Find(cur->parentId);
            if (!cur) break;
            m = Matrix4x4::Multiply(m, MakeWorldMatrix(*cur));
        }
        return m;
    }

    // 拡縮を取り除いた(回転 + 位置だけの)行列。カメラのビュー行列を作るときに使う。
    // 行ベクトル規約(行0〜2 が各軸、行3 が位置)で、16個の float が行優先に並ぶ前提
    inline Matrix4x4 StripScale(const Matrix4x4& world) {
        static_assert(sizeof(Matrix4x4) == sizeof(float) * 16, "Matrix4x4 must be 16 floats");
        Matrix4x4 m = world;
        float* p = reinterpret_cast<float*>(&m);
        for (int row = 0; row < 3; ++row) {
            float* r = p + row * 4;
            const float len = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
            if (len > 1e-6f) { r[0] /= len; r[1] /= len; r[2] /= len; }
        }
        return m;
    }

} // namespace EGGEngine