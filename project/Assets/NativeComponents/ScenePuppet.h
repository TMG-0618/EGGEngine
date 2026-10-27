#pragma once
// ============================================================
// ScenePuppet : タイトル・リザルトの背景で、リグ (Joint の階層) をループで動かす
//
//   付ける場所 : リグのいちばん上のオブジェクト (猿なら MonkeyRig、ハンターなら HunterRig)
//   mode
//     Taunt       : 猿。こっちを見ながら両腕を上げて、ゆらゆら揺れておちょくる (タイトル)
//     SitScratch  : 猿。床に座り込んで、ひじを横に張った片手で頭のてっぺんをかく (リザルト)
//                   姿勢は、シーンに置いた関節 (Joint の angle) をそのまま使う (エディタで姿勢を変えれば、その姿勢で動く)。
//                   動かすのは、右の前腕 (かく)・頭の傾き・呼吸だけ
//     HunterWatch : ハンター。太刀を右手 1 本で肩に担いで、猿を見張る (リザルト)
//   speed : 動きの速さ (1 = 標準)
//
//   猿の角度の決め方は MonkeyBoss2D と同じ (腕・脚は「体に対する」ではなく見た目の角度で指定)。
//   ただし上腕と手は Y (ひねり) も使う : 腕を上げたままひじを曲げると、前腕が頭の上へ回り込む。
//   ハンターは HunterPlayerController と同じ寸法・同じ解き方 (IK) で、足を床に着け、手を柄に合わせる。
// ============================================================
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/JointComponent.h"

namespace EGGEngine {

    class ScenePuppet final : public Component {
    public:
        void Start() override {
            time_ = 0.0f;
            ready_ = false;
        }

        void Update(float dt) override {
            if (!ready_ && !Init()) return;
            time_ += dt * speed_;
            if (mode_ == "Taunt") Taunt(time_);
            else if (mode_ == "SitScratch") SitScratch(time_);
            else HunterWatch(time_);
        }

        void Reflect(PropertyVisitor& v) override {
            static const std::vector<std::string> kModes = { "Taunt", "SitScratch", "HunterWatch" };
            v.Choice("mode", mode_, kModes);
            v.Float("speed", speed_, 0.01f);
        }

    private:
        static constexpr float kPi = 3.14159265f;
        static constexpr float kRadToDeg = 180.0f / kPi;

        // 猿の姿勢 (度)。arm / elbow / hand / thigh / shin / foot は見た目の角度。[0] = L、[1] = R
        struct MonkeyPose {
            float body = 0.0f, bodyRoll = 0.0f, head = 0.0f, headYaw = 0.0f, headRoll = 0.0f;
            float thigh[2] = {}, shin[2] = {}, foot[2] = {}, legSplay = 8.0f;
            float arm[2] = {}, armYaw[2] = {}, armSplay[2] = { 4.0f, 4.0f }, elbow[2] = {}, hand[2] = {}, handYaw[2] = {}, handRoll[2] = { 4.0f, 4.0f };
        };
        struct MonkeyLimb { JointComponent* upperArm = nullptr; JointComponent* forearm = nullptr; JointComponent* hand = nullptr;
                            JointComponent* thigh = nullptr; JointComponent* shin = nullptr; JointComponent* foot = nullptr; };
        struct HunterArm { GameObject shoulder; JointComponent* pitch = nullptr; JointComponent* roll = nullptr; JointComponent* elbow = nullptr; };
        struct HunterLeg { GameObject hip; JointComponent* hipJoint = nullptr; JointComponent* knee = nullptr; JointComponent* ankle = nullptr; };

        JointComponent* FindJoint(const char* name, GameObject* object = nullptr) {
            const GameObject part = owner.FindInChildren(name);
            if (object) *object = part;
            return part.IsValid() ? FindComponent<JointComponent>(part) : nullptr;
        }

        static void SetJoint(JointComponent* joint, const Vector3& degrees) {
            if (!joint) return;
            joint->SetAngle(degrees);
            joint->SnapToTarget();
        }

        bool Init() {
            if (!events) return false;
            if (mode_ == "HunterWatch") {
                root_ = owner.FindInChildren("HunterRoot");
                ground_ = owner.FindInChildren("HunterGround");
                swordPivot_ = owner.FindInChildren("SwordPivot");
                torsoJoint_ = FindJoint("Torso", &torso_);
                neckJoint_ = FindJoint("Neck");
                const char* sides[2] = { "L_", "R_" };
                for (int i = 0; i < 2; ++i) {
                    const std::string s = sides[i];
                    arms_[i].pitch = FindJoint((s + "Shoulder").c_str(), &arms_[i].shoulder);
                    arms_[i].roll = FindJoint((s + "ArmRoll").c_str());
                    arms_[i].elbow = FindJoint((s + "Elbow").c_str());
                    legs_[i].hipJoint = FindJoint((s + "Hip").c_str(), &legs_[i].hip);
                    legs_[i].knee = FindJoint((s + "Knee").c_str());
                    legs_[i].ankle = FindJoint((s + "Ankle").c_str());
                }
                if (!root_.IsValid() || !ground_.IsValid() || !torso_.IsValid() || !torsoJoint_) return false;
            } else {
                root_ = owner.FindInChildren("Monkey");
                body_ = FindJoint("Body");
                head_ = FindJoint("Head");
                limbs_[0] = { FindJoint("L_UpperArm"), FindJoint("L_Forearm"), FindJoint("L_Hand"),
                              FindJoint("L_Thigh"), FindJoint("L_Shin"), FindJoint("L_Foot") };
                limbs_[1] = { FindJoint("R_UpperArm"), FindJoint("R_Forearm"), FindJoint("R_Hand"),
                              FindJoint("R_Thigh"), FindJoint("R_Shin"), FindJoint("R_Foot") };
                if (!root_.IsValid() || !body_) return false;
            }
            rootHome_ = root_.GetPosition();
            // シーンに置いた関節の角度 (エディタで決めた姿勢)。SitScratch はこれを土台にして、少しだけ動かす
            JointComponent* joints[kJointCount] = { body_, head_,
                limbs_[0].upperArm, limbs_[0].forearm, limbs_[0].hand, limbs_[0].thigh, limbs_[0].shin, limbs_[0].foot,
                limbs_[1].upperArm, limbs_[1].forearm, limbs_[1].hand, limbs_[1].thigh, limbs_[1].shin, limbs_[1].foot };
            for (int i = 0; i < kJointCount; ++i) {
                joints_[i] = joints[i];
                baseAngles_[i] = joints[i] ? joints[i]->GetAngle() : Vector3{ 0.0f, 0.0f, 0.0f };
            }
            ready_ = true;
            return true;
        }

        // ============================================================
        // 猿
        // ============================================================
        // MonkeyBoss2D::ApplyPose と同じ変換 (side : L = -1, R = +1)。上腕と手は Y のひねりも足せる
        void ApplyMonkey(const MonkeyPose& p) {
            SetJoint(body_, { p.body, 0.0f, p.bodyRoll });
            SetJoint(head_, { p.head - p.body, p.headYaw, p.headRoll });
            for (int i = 0; i < 2; ++i) {
                const float side = i == 0 ? -1.0f : 1.0f;
                const MonkeyLimb& l = limbs_[i];
                SetJoint(l.upperArm, { p.arm[i] - p.body, side * p.armYaw[i], -side * p.armSplay[i] });
                SetJoint(l.forearm, { p.elbow[i], 0.0f, 0.0f });
                SetJoint(l.hand, { p.hand[i] - (p.arm[i] + p.elbow[i]), side * p.handYaw[i], side * p.handRoll[i] });
                SetJoint(l.thigh, { p.thigh[i] - p.body, 0.0f, -side * p.legSplay });
                SetJoint(l.shin, { p.shin[i] - p.thigh[i], 0.0f, 0.0f });
                SetJoint(l.foot, { p.foot[i] - p.shin[i], 0.0f, side * p.legSplay });
            }
        }

        // ---- タイトル : 両腕を上げて左右にゆらゆら。手首をぱたぱたさせてあおる ----
        void Taunt(float t) {
            const float w = 2.0f * kPi * 0.8f;
            const float s = std::sin(w * t), c = std::cos(w * t);
            const float flap = 0.5f + 0.5f * std::sin(2.0f * w * t);
            MonkeyPose p;
            p.body = -6.0f; p.bodyRoll = 12.0f * s;
            p.head = 4.0f; p.headYaw = 10.0f * s; p.headRoll = -12.0f * s;
            for (int i = 0; i < 2; ++i) { p.thigh[i] = 55.0f; p.shin[i] = -50.0f; p.foot[i] = 0.0f; }
            p.legSplay = -20.0f;
            p.arm[0] = 150.0f + 10.0f * c; p.armSplay[0] = 45.0f + 15.0f * s; p.elbow[0] = 30.0f + 30.0f * flap;          p.hand[0] = 200.0f;
            p.arm[1] = 150.0f - 10.0f * c; p.armSplay[1] = 45.0f - 15.0f * s; p.elbow[1] = 30.0f + 30.0f * (1.0f - flap); p.hand[1] = 200.0f;
            ApplyMonkey(p);
            // 跳ねるように上下 + 左右へ揺れる
            root_.SetPosition({ rootHome_.x + 0.12f * s, rootHome_.y + 0.06f * std::fabs(std::sin(2.0f * w * t)), rootHome_.z });
        }

        // ---- リザルト : シーンに置いた姿勢のまま、右手で頭のてっぺんをぼりぼりかく ----
        //   関節の角度 = シーンの角度 + 動き。体の呼吸の分は、体の子 (頭・上腕・太もも) で打ち消して、手足の向きは変えない
        void SitScratch(float t) {
            if (joints_[kBody] == nullptr) return;
            const float envelope = 0.65f + 0.35f * std::sin(2.0f * kPi * 0.45f * t);   // かく強さに波をつける
            const float sc = std::sin(2.0f * kPi * 3.2f * t) * envelope;
            const float breath = 1.5f * std::sin(2.0f * kPi * 0.35f * t);
            Vector3 offsets[kJointCount] = {};
            offsets[kBody].x = breath;
            for (int i : { kHead, kUpperArmL, kThighL, kUpperArmR, kThighR }) offsets[i].x = -breath;
            offsets[kHead].z += 3.0f * sc;          // かくのに合わせて頭が少し揺れる
            offsets[kForearmR].x += 12.0f * sc;     // ひじの曲げ伸ばしで、手が頭の上を前後にこする
            for (int i = 0; i < kJointCount; ++i) {
                const Vector3& b = baseAngles_[i];
                SetJoint(joints_[i], Vector3{ b.x + offsets[i].x, b.y + offsets[i].y, b.z + offsets[i].z });
            }
        }

        // ============================================================
        // ハンター : 太刀を右手で肩に担いで立つ (寸法は HunterPlayerController と同じ。胴体の空間、-Z が前、-X がキャラの右)
        // ============================================================
        void HunterWatch(float t) {
            const float breath = std::sin(2.0f * kPi * 0.3f * t);
            const float look = std::sin(2.0f * kPi * 0.07f * t);
            const float lean = -2.0f + 1.2f * breath;

            root_.SetPosition({ rootHome_.x, kHunterRootY + 0.04f * breath, rootHome_.z });
            SetJoint(torsoJoint_, { lean, 0.0f, 0.0f });
            SetJoint(neckJoint_, { 4.0f - lean - 1.0f * breath, 8.0f * look, 0.0f });

            // ---- 脚 : 足の裏を床 (HunterGround) に着ける。前足は少し前、後ろ足は少し後ろ ----
            const Matrix4x4 worldToTorso = Matrix4x4::Inverse(torso_.GetWorldMatrix());
            const Matrix4x4 groundToTorso = Matrix4x4::Multiply(ground_.GetWorldMatrix(), worldToTorso);
            SolveLeg(legs_[0], groundToTorso, -0.15f, lean);
            SolveLeg(legs_[1], groundToTorso, 0.35f, lean);

            // ---- 太刀 : 右手で柄 (つばのすぐ下) を持ち、刃を右肩に乗せて後ろへ流す ----
            const Vector3 grip{ -1.15f, 2.5f, -0.95f };                 // 右手 (肩の前、肩と同じくらいの高さ)
            const Vector3 bladeDir = Normalize({ 0.45f, 0.30f, 0.85f });    // 刃の向き : 後ろ・少し上・頭の後ろ側へ
            if (swordPivot_.IsValid()) {
                const float pitch = std::acos((std::clamp)(bladeDir.y, -1.0f, 1.0f)) * kRadToDeg;
                const float yaw = std::atan2(bladeDir.x, bladeDir.z) * kRadToDeg;
                swordPivot_.SetRotation({ pitch, yaw, 0.0f });              // 刀のモデルは +Y が切っ先
                swordPivot_.SetPosition(grip - bladeDir * kGripTop);         // つばのすぐ下 (SwordPivot の +0.30) を手に
            }
            // arms_[0] (L_ = モデルの -X 側) がキャラの右腕 : 柄を持つ。arms_[1] (左腕) は体の横に下ろす
            SolveArm(arms_[0], grip);
            SolveArm(arms_[1], { 1.05f, 0.15f + 0.05f * breath, -0.2f });
        }

        static Vector3 Normalize(const Vector3& v) {
            const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return length > 1e-6f ? Vector3{ v.x / length, v.y / length, v.z / length } : Vector3{ 0.0f, 1.0f, 0.0f };
        }

        // HunterPlayerController::SolveArm と同じ (target は胴体の空間)
        static void SolveArm(const HunterArm& arm, const Vector3& target) {
            if (!arm.pitch || !arm.shoulder.IsValid()) return;
            const Vector3 t = target - arm.shoulder.GetPosition();
            const float l1 = kUpperArm, l2 = kForearm;
            const float length = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z);
            const float d = (std::clamp)(length, std::fabs(l1 - l2) + 1e-3f, l1 + l2 - 1e-3f);
            const float elbow = kPi - std::acos((std::clamp)((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
            const float beta = std::atan2(l2 * std::sin(elbow), l1 + l2 * std::cos(elbow));
            const float inv = length > 1e-6f ? 1.0f / length : 0.0f;
            const Vector3 dir{ t.x * inv, t.y * inv, t.z * inv };
            const float cb = std::cos(beta), sb = std::sin(beta);
            const float side = std::asin((std::clamp)(dir.x / (std::max)(cb, 1e-4f), -1.0f, 1.0f));
            const float k = cb * std::cos(side);
            const float pitch = std::atan2(dir.z, dir.y) - std::atan2(-sb, -k);
            SetJoint(arm.pitch, { pitch * kRadToDeg, 0.0f, 0.0f });
            SetJoint(arm.roll, { 0.0f, 0.0f, side * kRadToDeg });
            SetJoint(arm.elbow, { elbow * kRadToDeg, 0.0f, 0.0f });
        }

        // HunterPlayerController::SolveLeg と同じ (z : 床の上の足の裏の前後位置。-Z が前)
        static void SolveLeg(const HunterLeg& leg, const Matrix4x4& groundToTorso, float z, float lean) {
            if (!leg.hipJoint || !leg.hip.IsValid()) return;
            const Vector3 sole{ 0.0f, 0.0f, z };
            const Vector3 ankle = sole - kSoleFromAnkle;
            const Vector3 a = Matrix4x4::Transform(ankle, groundToTorso) - leg.hip.GetPosition();
            const float l1 = kThigh, l2 = kShin;
            float d = std::sqrt(a.y * a.y + a.z * a.z);
            d = (std::clamp)(d, std::fabs(l1 - l2) + 1e-3f, l1 + l2 - 1e-3f);
            const float phi = std::atan2(-a.z, -a.y);
            const float alpha = std::acos((std::clamp)((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f));
            const float knee = std::acos((std::clamp)((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
            const float thigh = (phi + alpha) * kRadToDeg;
            const float bend = -(kPi - knee) * kRadToDeg;
            SetJoint(leg.hipJoint, { thigh, 0.0f, 0.0f });
            SetJoint(leg.knee, { bend, 0.0f, 0.0f });
            SetJoint(leg.ankle, { -(lean + thigh + bend), 0.0f, 0.0f });     // 足の裏を床と平行に
        }

        // ハンターの寸法 (HunterPlayerController.cpp と同じ値)
        static constexpr float kUpperArm = 1.12f, kForearm = 1.26f;
        static constexpr float kThigh = 1.45f, kShin = 1.45f;
        static constexpr float kGripTop = 0.30f;                       // SwordPivot から右手で持つ所まで
        static constexpr float kHunterRootY = 3.05f;                   // 立ち姿の腰の高さ (構えより少し伸ばす)
        static inline const Vector3 kSoleFromAnkle{ 0.0f, -0.16f, -0.12f };

        std::string mode_ = "Taunt";
        float speed_ = 1.0f;

        bool ready_ = false;
        float time_ = 0.0f;
        GameObject root_;
        Vector3 rootHome_{};
        // 猿
        JointComponent* body_ = nullptr;
        JointComponent* head_ = nullptr;
        MonkeyLimb limbs_[2];
        // 猿の関節 (SitScratch がシーンの角度を土台にする)
        enum { kBody, kHead, kUpperArmL, kForearmL, kHandL, kThighL, kShinL, kFootL,
               kUpperArmR, kForearmR, kHandR, kThighR, kShinR, kFootR, kJointCount };
        JointComponent* joints_[kJointCount] = {};
        Vector3 baseAngles_[kJointCount] = {};
        // ハンター
        GameObject ground_, torso_, swordPivot_;
        JointComponent* torsoJoint_ = nullptr;
        JointComponent* neckJoint_ = nullptr;
        HunterArm arms_[2];
        HunterLeg legs_[2];
    };

} // namespace EGGEngine
