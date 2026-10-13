#include "EGGEngine/Component/IKComponent.h"
#include "EGGEngine/Component/JointComponent.h"
#include <cmath>

namespace EGGEngine {

    const std::vector<std::string>& IKComponent::TargetModes() {
        static const std::vector<std::string> m = { "Object", "Ground" };
        return m;
    }

    void IKComponent::Reflect(PropertyVisitor& v) {
        v.Int("chainLength", chainLength_);
        v.Bool("includeSelf", includeSelf_);
        v.Choice("targetMode", targetMode_, TargetModes());
        v.ObjectRef("target", target_);
        v.Vec3("targetOffset", targetOffset_, 0.01f);
        v.Vec3("effector", effector_, 0.01f);
        v.Float("weight", weight_, 0.01f);
        v.Int("iterations", iterations_);
        v.Float("tolerance", tolerance_, 0.001f);
        v.Float("rayHeight", rayHeight_, 0.01f);
        v.Float("maxDrop", maxDrop_, 0.01f);
        v.Float("footOffset", footOffset_, 0.005f);
    }

    void IKComponent::Start() {
        reached_ = false;
        CollectChain();
    }

    void IKComponent::CollectChain() {
        chain_.clear();
        if (!events) return;
        const int wanted = (std::clamp)(chainLength_, 1, 16);
        uint32_t id = includeSelf_ ? owner.GetId() : owner.GetParentId();
        for (int guard = 0; guard < 64 && id != 0 && static_cast<int>(chain_.size()) < wanted; ++guard) {
            if (const auto* components = events->GetComponents(id)) {
                for (Component* c : *components) {
                    if (auto* joint = dynamic_cast<JointComponent*>(c)) {
                        chain_.push_back({ owner.WithId(id), joint });
                        break;
                    }
                }
            }
            id = owner.WithId(id).GetParentId();
        }
    }

    Vector3 IKComponent::EffectorWorld() const {
        return Matrix4x4::Transform(effector_, owner.GetWorldMatrix());
    }

    bool IKComponent::FindTarget(Vector3& out) {
        if (targetMode_ == "Ground") {
            if (!events) return false;
            // 体 (一番上の親とその子孫) 自身には当てない
            uint32_t root = owner.GetId();
            for (int guard = 0; guard < 64; ++guard) {
                const uint32_t parent = owner.WithId(root).GetParentId();
                if (parent == 0) break;
                root = parent;
            }
            // アニメーションの姿勢での足の位置の、rayHeight 上から真下へ
            const Vector3 foot = EffectorWorld();
            const Vector3 origin{ foot.x, foot.y + rayHeight_, foot.z };
            Vector3 hit, normal;
            if (!events->Raycast(origin, Vector3{ 0.0f, -1.0f, 0.0f }, rayHeight_ + (std::max)(maxDrop_, 0.0f), root, hit, normal)) {
                return false;
            }
            out = hit + normal * footOffset_;
            return true;
        }
        if (overrideTarget_) { out = targetPosition_ + targetOffset_; return true; }
        const GameObject target = owner.WithId(target_);
        if (target_ == 0 || !target.IsValid()) return false;
        out = target.GetWorldPosition() + targetOffset_;
        return true;
    }

    // ============================================================
    // 解き方 : 各 Joint の、回せる軸 1 本ずつについて「少し回すと先端が目標に近づくか」を試し、
    //          近づく向きに回す。どの軸でも近づかなくなったら、回す量を半分にしてもう一度 (パターンサーチ)。
    //          角度は Joint の Constrain (type・制限) を必ず通すので、ありえない曲がり方はしない
    // ============================================================
    void IKComponent::LateUpdate(float /*dt*/) {
        reached_ = false;
        if (chain_.empty()) CollectChain();
        const float weight = (std::clamp)(weight_, 0.0f, 1.0f);
        if (chain_.empty() || weight <= 0.0f) return;

        Vector3 target;
        if (!FindTarget(target)) return;

        // 出発点 = 今の (アニメーションの) 角度
        std::vector<Vector3> start(chain_.size()), angles(chain_.size());
        for (size_t i = 0; i < chain_.size(); ++i) start[i] = angles[i] = chain_[i].joint->GetAngle();

        auto apply = [&](const std::vector<Vector3>& a) {
            for (size_t i = 0; i < chain_.size(); ++i) chain_[i].object.SetJointState(chain_[i].joint->MakeState(a[i]));
        };
        auto distanceSq = [&](const std::vector<Vector3>& a) {
            apply(a);
            const Vector3 d = EffectorWorld() - target;
            return Vector3::Dot(d, d);
        };

        float best = distanceSq(angles);
        const float toleranceSq = tolerance_ * tolerance_;
        float step = 8.0f;   // 度
        for (int iteration = 0; iteration < (std::max)(iterations_, 1) && best > toleranceSq && step > 0.05f; ++iteration) {
            bool improved = false;
            for (size_t i = 0; i < chain_.size(); ++i) {
                const JointComponent& joint = *chain_[i].joint;
                int axes[3] = { 0, 1, 2 };
                int axisCount = 3;
                if (joint.GetType() == JointComponent::Type::Fixed) axisCount = 0;
                else if (joint.GetType() == JointComponent::Type::Hinge) { axes[0] = joint.GetHingeAxis(); axisCount = 1; }
                for (int k = 0; k < axisCount; ++k) {
                    for (const float sign : { 1.0f, -1.0f }) {
                        std::vector<Vector3> trial = angles;
                        Vector3& a = trial[i];
                        (axes[k] == 0 ? a.x : axes[k] == 1 ? a.y : a.z) += sign * step;
                        a = joint.Constrain(a);
                        const float d = distanceSq(trial);
                        if (d + 1e-9f < best) {
                            best = d;
                            angles = std::move(trial);
                            improved = true;
                            break;
                        }
                    }
                }
            }
            if (!improved) step *= 0.5f;
        }

        // weight で、アニメーションの角度と混ぜて決める
        for (size_t i = 0; i < chain_.size(); ++i) {
            const Vector3 result = start[i] + (angles[i] - start[i]) * weight;
            chain_[i].joint->SetAngle(result);
            chain_[i].joint->SnapToTarget();
        }
        reached_ = best <= (std::max)(toleranceSq, 0.0001f) * 4.0f;
    }

} // namespace EGGEngine
