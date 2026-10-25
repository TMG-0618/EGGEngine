#include "EGGEngine/Component/CameraComponents.h"

namespace EGGEngine {

    void CameraComponent::Reflect(PropertyVisitor& v) {
        v.Int("cameraIndex", cameraIndex_);
        v.Bool("isStarting", isStarting_);
        v.Float("fov", fovDegrees_, 0.1f);      // 度(縦方向)
        v.Float("nearZ", nearZ_, 0.01f);
        v.Float("farZ", farZ_, 1.0f);
        // カメラの正面を画面のどこに映すか(0〜1。0.5 = 真ん中。x を小さくすると左寄りに映る。向きはそのまま)
        v.Float("screenCenterX", screenCenterX_, 0.005f);
        v.Float("screenCenterY", screenCenterY_, 0.005f);
    }

    void FollowCamera::LateUpdate(float dt) {
        if (!enabled_ || targetId_ == 0) return;
        const GameObject target = owner.WithId(targetId_);
        if (!target.IsValid()) return;

        const Vector3 targetPos = target.GetWorldPosition();
        const Vector3 desired{ targetPos.x + offset_.x, targetPos.y + offset_.y, targetPos.z + offset_.z };

        // フレームレートに依存しない指数スムージング
        const float alpha = (snap_ || delay_ <= 0.0f) ? 1.0f : 1.0f - std::exp(-dt / delay_);

        const Vector3 cur = owner.GetWorldPosition();
        owner.SetWorldPosition(Vector3{
            cur.x + (desired.x - cur.x) * alpha,
            cur.y + (desired.y - cur.y) * alpha,
            cur.z + (desired.z - cur.z) * alpha });

        if (lookAtTarget_) {
            const Vector3 camPos = owner.GetWorldPosition();
            const float dx = targetPos.x + lookAtOffset_.x - camPos.x;
            const float dy = targetPos.y + lookAtOffset_.y - camPos.y;
            const float dz = targetPos.z + lookAtOffset_.z - camPos.z;
            const float horizontal = std::sqrt(dx * dx + dz * dz);
            if (horizontal > 1e-5f || std::fabs(dy) > 1e-5f) {
                // 左手系・+Z が正面。ヨー = Y軸回り、ピッチ = X軸回り(下を向くと正)。回転順は X→Y→Z を想定
                const float yaw = std::atan2(dx, dz) * kRadToDeg;
                const float pitch = -std::atan2(dy, horizontal) * kRadToDeg;
                Vector3 r = owner.GetRotation();
                r.x += DeltaAngle(r.x, pitch) * alpha;
                r.y += DeltaAngle(r.y, yaw) * alpha;
                r.z = 0.0f;
                owner.SetRotation(r);
            }
        }
        snap_ = false;
    }

    void FollowCamera::Reflect(PropertyVisitor& v) {
        v.ObjectRef("target", targetId_);
        v.Vec3("offset", offset_, 0.05f);
        v.Float("delay", delay_, 0.01f);
        v.Bool("lookAtTarget", lookAtTarget_);
        v.Vec3("lookAtOffset", lookAtOffset_, 0.05f);
    }

    float FollowCamera::DeltaAngle(float from, float to) {
        float d = std::fmod(to - from, 360.0f);
        if (d > 180.0f) d -= 360.0f;
        else if (d < -180.0f) d += 360.0f;
        return d;
    }

} // namespace EGGEngine
