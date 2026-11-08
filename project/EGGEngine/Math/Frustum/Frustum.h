#pragma once
// ============================================================
// Frustum : 視錐台 (カメラに映る範囲) で、物が画面に入るかを調べる (視錐台カリング)
//
//   Frustum f = Frustum::FromViewProjection(camera.GetViewProjectionMatrix());
//   if (!f.IntersectsBounds(model->GetBoundsMin(), model->GetBoundsMax(), world)) continue;   // 完全に画面の外 → 描かない
//
//   ・ビュー × プロジェクション行列 (行ベクトル規約 v * M、DirectX と同じ奥行き 0〜1) から 6 枚の面を取り出す
//     (Gribb / Hartmann の方法。透視投影でも平行投影 (影の正射影) でも使える)
//   ・判定は「箱が面の外側に完全に出ているか」だけ。少しでも入っていれば見えるとする (見えない物を描くことはあっても、
//     見える物を消すことは無い)
//   ・useNear = false : 手前の面を使わない (影の正射影など、手前で切らない物に)
// ============================================================
#include <cmath>

#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"

namespace EGGEngine {

    struct Frustum {
        // a*x + b*y + c*z + d >= 0 が内側 (a, b, c は長さ 1)
        struct Plane { float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f; };
        Plane planes[6];
        int count = 0;

        static Frustum FromViewProjection(const Matrix4x4& viewProjection, bool useNear = true, bool useFar = true) {
            Frustum f;
            // 行ベクトル規約 : クリップ座標の k 番目 = (x, y, z, 1) と k 列目の内積
            auto column = [&viewProjection](int k, int r) { return viewProjection.m[r][k]; };
            auto add = [&f](float a, float b, float c, float d) {
                const float length = std::sqrt(a * a + b * b + c * c);
                if (length < 1e-8f) return;
                f.planes[f.count++] = Plane{ a / length, b / length, c / length, d / length };
            };
            auto combine = [&](int k, float sign) {      // w ± (k 列目)
                add(column(3, 0) + sign * column(k, 0), column(3, 1) + sign * column(k, 1),
                    column(3, 2) + sign * column(k, 2), column(3, 3) + sign * column(k, 3));
            };
            combine(0, 1.0f);       // 左   : -w <= x
            combine(0, -1.0f);      // 右   :  x <= w
            combine(1, 1.0f);       // 下   : -w <= y
            combine(1, -1.0f);      // 上   :  y <= w
            if (useNear) add(column(2, 0), column(2, 1), column(2, 2), column(2, 3));     // 手前 : 0 <= z
            if (useFar) combine(2, -1.0f);                                                 // 奥   : z <= w
            return f;
        }

        // ワールドの軸にそろった箱 (中心と、半分の大きさ) が、少しでも中に入っているか
        bool IntersectsBox(const Vector3& center, const Vector3& extents) const {
            for (int i = 0; i < count; ++i) {
                const Plane& p = planes[i];
                const float distance = p.a * center.x + p.b * center.y + p.c * center.z + p.d;
                const float radius = std::fabs(p.a) * extents.x + std::fabs(p.b) * extents.y + std::fabs(p.c) * extents.z;
                if (distance + radius < 0.0f) return false;     // 箱がこの面の外側に完全に出ている
            }
            return true;
        }

        // モデルの外枠 (モデルの中の座標) を world 行列で置いたとき、少しでも中に入っているか。margin だけ外枠を広げる
        bool IntersectsBounds(const Vector3& localMin, const Vector3& localMax, const Matrix4x4& world, float margin = 0.0f) const {
            const Vector3 c{ (localMin.x + localMax.x) * 0.5f, (localMin.y + localMax.y) * 0.5f, (localMin.z + localMax.z) * 0.5f };
            const Vector3 e{ (localMax.x - localMin.x) * 0.5f, (localMax.y - localMin.y) * 0.5f, (localMax.z - localMin.z) * 0.5f };
            const Matrix4x4& m = world;
            // 中心は行列で動かし、半分の大きさは行列の絶対値で広げる (回転・拡大しても、箱を全部囲む軸にそろった箱になる)
            const Vector3 center{
                c.x * m.m[0][0] + c.y * m.m[1][0] + c.z * m.m[2][0] + m.m[3][0],
                c.x * m.m[0][1] + c.y * m.m[1][1] + c.z * m.m[2][1] + m.m[3][1],
                c.x * m.m[0][2] + c.y * m.m[1][2] + c.z * m.m[2][2] + m.m[3][2] };
            const Vector3 extents{
                std::fabs(m.m[0][0]) * e.x + std::fabs(m.m[1][0]) * e.y + std::fabs(m.m[2][0]) * e.z + margin,
                std::fabs(m.m[0][1]) * e.x + std::fabs(m.m[1][1]) * e.y + std::fabs(m.m[2][1]) * e.z + margin,
                std::fabs(m.m[0][2]) * e.x + std::fabs(m.m[1][2]) * e.y + std::fabs(m.m[2][2]) * e.z + margin };
            return IntersectsBox(center, extents);
        }
    };

} // namespace EGGEngine
