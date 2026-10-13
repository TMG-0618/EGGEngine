#include "EGGEngine/Component/JointComponent.h"
#include <cmath>

namespace EGGEngine {

    const std::vector<std::string>& JointComponent::Types() {
        static const std::vector<std::string> t = { "Ball", "Hinge", "Fixed" };
        return t;
    }
    const std::vector<std::string>& JointComponent::AxisSpaces() {
        static const std::vector<std::string> s = { "Parent", "Surface" };
        return s;
    }
    const std::vector<std::string>& JointComponent::Axes() {
        static const std::vector<std::string> a = { "X", "Y", "Z" };
        return a;
    }

    void JointComponent::Reflect(PropertyVisitor& v) {
        v.Choice("jointType", type_, Types());
        v.Vec3("anchor", anchor_, 0.01f);
        v.Vec3("anchorNormal", anchorNormal_, 0.01f);
        v.Choice("axisSpace", axisSpace_, AxisSpaces());
        v.Choice("hingeAxis", hingeAxis_, Axes());
        v.Vec3("angle", angle_, 0.5f);
        v.Bool("useLimits", useLimits_);
        v.Vec3("minAngle", minAngle_, 0.5f);
        v.Vec3("maxAngle", maxAngle_, 0.5f);
        v.Float("followSpeed", followSpeed_, 0.1f);
    }

    JointComponent::Type JointComponent::GetType() const {
        if (type_ == "Hinge") return Type::Hinge;
        if (type_ == "Fixed") return Type::Fixed;
        return Type::Ball;
    }

    int JointComponent::HingeAxisIndex() const {
        return hingeAxis_ == "Y" ? 1 : (hingeAxis_ == "Z" ? 2 : 0);
    }

    void JointComponent::SetHingeAngle(float degrees) {
        Vector3 a{ 0.0f, 0.0f, 0.0f };
        const int axis = HingeAxisIndex();
        (axis == 0 ? a.x : axis == 1 ? a.y : a.z) = degrees;
        angle_ = a;
    }

    float JointComponent::GetHingeAngle() const {
        const int axis = HingeAxisIndex();
        return axis == 0 ? current_.x : axis == 1 ? current_.y : current_.z;
    }

    Vector3 JointComponent::Constrain(const Vector3& degrees) const {
        Vector3 a = degrees;
        switch (GetType()) {
        case Type::Fixed:
            return Vector3{ 0.0f, 0.0f, 0.0f };
        case Type::Hinge: {
            // 決めた 1 軸以外は回さない
            const int axis = HingeAxisIndex();
            if (axis != 0) a.x = 0.0f;
            if (axis != 1) a.y = 0.0f;
            if (axis != 2) a.z = 0.0f;
            break;
        }
        default: break;
        }
        if (useLimits_) {
            auto clamp = [](float v, float lo, float hi) { return (std::clamp)(v, (std::min)(lo, hi), (std::max)(lo, hi)); };
            a.x = clamp(a.x, minAngle_.x, maxAngle_.x);
            a.y = clamp(a.y, minAngle_.y, maxAngle_.y);
            a.z = clamp(a.z, minAngle_.z, maxAngle_.z);
        }
        return a;
    }

    SceneObjectData::JointState JointComponent::MakeState(const Vector3& degrees) const {
        SceneObjectData::JointState state;
        state.active = true;
        state.anchor = anchor_;
        state.normal = anchorNormal_;
        state.surfaceAxes = axisSpace_ == "Surface";
        state.angle = ToRadians(Constrain(degrees));
        return state;
    }

    void JointComponent::SnapToTarget() {
        current_ = Constrain(angle_);
        WriteState();
    }

    void JointComponent::Start() {
        SnapToTarget();
    }

    void JointComponent::Update(float dt) {
        // 目標の角度へ追いかける (followSpeed が 0 ならすぐ)。物理 (当たり判定) の前に姿勢を確定させる
        const Vector3 target = Constrain(angle_);
        if (followSpeed_ <= 0.0f) {
            current_ = target;
        } else {
            const float t = 1.0f - std::exp(-followSpeed_ * (std::max)(dt, 0.0f));
            current_ = current_ + (target - current_) * t;
        }
        WriteState();
    }

    void JointComponent::LateUpdate(float /*dt*/) {
        // 他のコンポーネントが Update で角度を変えた分も、このフレームの表示に反映する
        if (followSpeed_ <= 0.0f) current_ = Constrain(angle_);
        WriteState();
    }

    void JointComponent::WriteState() {
        owner.SetJointState(MakeState(current_));
    }

} // namespace EGGEngine
