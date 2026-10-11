#include "EGGEngine/Component/RigidbodyComponent.h"

namespace EGGEngine {

    void RigidbodyComponent::Start() {
        velocity_ = {};
        grounded_ = false;
        wasGrounded_ = false;
    }

    void RigidbodyComponent::Update(float dt) {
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

    void RigidbodyComponent::Reflect(PropertyVisitor& v) {
        v.Float("mass", mass_, 0.1f);
        v.Bool("isKinematic", isKinematic_);
        v.Bool("useGravity", useGravity_);
        v.Float("gravity", gravity_, 0.1f);
        v.Float("groundFriction", groundFriction_, 0.1f);
        v.Float("maxFallSpeed", maxFallSpeed_, 0.5f);
    }

    void RigidbodyComponent::ResolveContact(const Vector3& outwardNormal) {
        if (outwardNormal.y > 0.5f) grounded_ = true;
        const float intoSurface = Vector3::Dot(velocity_, outwardNormal);
        if (intoSurface < 0.0f) velocity_ -= outwardNormal * intoSurface;
    }

} // namespace EGGEngine
