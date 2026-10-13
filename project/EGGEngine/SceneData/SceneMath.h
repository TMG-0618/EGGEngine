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

    // 関節の回転 (親の空間での回転行列)。local = 関節を入れる前の自分のローカル行列
    inline Matrix4x4 MakeJointRotation(const SceneObjectData::JointState& joint, const Matrix4x4& local) {
        const Matrix4x4 rotation = Matrix4x4::Multiply(Matrix4x4::MakeRotateXMatrix(joint.angle.x),
            Matrix4x4::Multiply(Matrix4x4::MakeRotateYMatrix(joint.angle.y), Matrix4x4::MakeRotateZMatrix(joint.angle.z)));
        if (!joint.surfaceAxes) return rotation;

        // 面の向き (anchor の法線) を Y 軸にした座標軸 (親の空間) を作り、その軸で回す
        Vector3 n = Matrix4x4::TransformNormal(joint.normal, local);
        const float length = Vector3::Length(n);
        n = length > 1e-6f ? n / length : Vector3{ 0.0f, 1.0f, 0.0f };
        const Vector3 helper = std::fabs(n.x) < 0.9f ? Vector3{ 1.0f, 0.0f, 0.0f } : Vector3{ 0.0f, 0.0f, 1.0f };
        const Vector3 z = Vector3::Normalize(Vector3::Cross(helper, n));
        const Vector3 x = Vector3::Cross(n, z);
        Matrix4x4 frame = Matrix4x4::MakeIdentity();     // 行 = 軸 (行ベクトル規約)
        frame.m[0][0] = x.x; frame.m[0][1] = x.y; frame.m[0][2] = x.z;
        frame.m[1][0] = n.x; frame.m[1][1] = n.y; frame.m[1][2] = n.z;
        frame.m[2][0] = z.x; frame.m[2][1] = z.y; frame.m[2][2] = z.z;
        // 軸の座標に直す → 回す → 親の空間に戻す
        return Matrix4x4::Multiply(Matrix4x4::Transpose(frame), Matrix4x4::Multiply(rotation, frame));
    }

    // ★自分のローカル行列のみ(親は含まない)。親込みは ComputeWorldMatrix を使う
    //   関節 (o.joint) があれば、anchor (モデルの面の上の点) を中心に回した分を足す。
    //   anchor はモデルのローカル座標なので、モデルの原点や向きがどうなっていても、その点を中心に回る
    inline Matrix4x4 MakeWorldMatrix(const SceneObjectData& o) {
        const Matrix4x4 local = Matrix4x4::MakeAffinMatrix(o.scale, ToRadians(o.rotate), o.translate);
        if (!o.joint.active) return local;
        const Vector3 pivot = Matrix4x4::Transform(o.joint.anchor, local);     // anchor の、親の空間での位置
        return Matrix4x4::Multiply(local, Matrix4x4::Multiply(Matrix4x4::MakeTranslateMatrix(-pivot),
            Matrix4x4::Multiply(MakeJointRotation(o.joint, local), Matrix4x4::MakeTranslateMatrix(pivot))));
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