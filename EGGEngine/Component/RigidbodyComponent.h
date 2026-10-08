#pragma once

#include <algorithm>

#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    // ============================================================
    // Rigidbody : 重力と、コライダー同士の押し出しを受けるための部品
    //   ※同じオブジェクトに(トリガーでない)コライダーを付けておくこと
    //
    //   isKinematic = false (通常)
    //     ・useGravity が ON なら重力で落ちる
    //     ・地形(Rigidbody なしのコライダー)やキネマティックな相手には一方的に押し出される
    //     ・通常の Rigidbody 同士は mass の比で押し合う(重いほど動かない)
    //   isKinematic = true
    //     ・重力も速度も効かない(useGravity が ON でも落ちない)。位置はコンポーネントやアニメで動かす
    //     ・地形からは押し出される(壁抜けしない)が、他の Rigidbody には押されない
    //     ・床や動く足場など「押されて動いてほしくない物」に付ける
    //
    //   groundFriction : 接地中、横方向の速度が減る強さ(0 = 滑り続ける)
    //   maxFallSpeed   : 落下速度の上限(速すぎて床をすり抜けるのを防ぐ)
    // ============================================================
    class RigidbodyComponent final : public Component {
    public:
        void Start() override {
            velocity_ = {};
            grounded_ = false;
            wasGrounded_ = false;
        }

        void Update(float dt) override {
            // 接地は「直前の衝突解決で床に乗っていたか」。毎フレーム取り直す
            wasGrounded_ = grounded_;
            grounded_ = false;
            if (isKinematic_ || dt <= 0.0f) return;

            // 読み込み直後などの長いフレームで床をすり抜けないよう、1回の積分時間に上限を付ける
            dt = (std::min)(dt, kMaxStep);

            if (wasGrounded_ && groundFriction_ > 0.0f) {
                const float keep = (std::max)(0.0f, 1.0f - groundFriction_ * dt);
                velocity_.x *= keep;
                velocity_.z *= keep;
            }
            if (useGravity_) velocity_.y -= gravity_ * dt;
            if (maxFallSpeed_ > 0.0f && velocity_.y < -maxFallSpeed_) velocity_.y = -maxFallSpeed_;
            owner.Translate(velocity_ * dt);
        }

        void Reflect(PropertyVisitor& v) override {
            v.Float("mass", mass_, 0.1f);
            v.Bool("isKinematic", isKinematic_);
            v.Bool("useGravity", useGravity_);
            v.Float("gravity", gravity_, 0.1f);
            v.Float("groundFriction", groundFriction_, 0.1f);
            v.Float("maxFallSpeed", maxFallSpeed_, 0.5f);
        }

        float GetMass() const { return (std::max)(0.001f, mass_); }
        bool IsKinematic() const { return isKinematic_; }
        bool UsesGravity() const { return useGravity_ && !isKinematic_; }
        // 床(上向きの面)に乗っているか
        bool IsGrounded() const { return grounded_ || wasGrounded_; }
        const Vector3& GetVelocity() const { return velocity_; }
        void SetVelocity(const Vector3& velocity) { velocity_ = velocity; }
        void AddVelocity(const Vector3& velocity) { velocity_ += velocity; }

        // 接触面にめり込む向きの速度だけを消す(SceneObjectManager の衝突解決から呼ばれる)
        void ResolveContact(const Vector3& outwardNormal) {
            if (outwardNormal.y > 0.5f) grounded_ = true;
            const float intoSurface = Vector3::Dot(velocity_, outwardNormal);
            if (intoSurface < 0.0f) velocity_ -= outwardNormal * intoSurface;
        }

    private:
        static constexpr float kMaxStep = 1.0f / 30.0f;

        float mass_ = 1.0f;
        bool isKinematic_ = false;
        bool useGravity_ = true;
        float gravity_ = 9.81f;
        float groundFriction_ = 8.0f;
        float maxFallSpeed_ = 40.0f;

        // 実行時の状態
        Vector3 velocity_{ 0.0f, 0.0f, 0.0f };
        bool grounded_ = false;
        bool wasGrounded_ = false;
    };

} // namespace EGGEngine
