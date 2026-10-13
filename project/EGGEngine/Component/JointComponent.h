#pragma once
// ============================================================
// Joint : 関節。オブジェクトを、モデルの面の上の 1 点 (アンカー) を中心に回す
//
//   人型やモンスターを、部品ごとのモデル (胴・上腕・前腕・もも・すね…) の親子で組み、
//   子の部品にこのコンポーネントを付けて関節にする。
//   例) 胴 ─ 右もも(Joint: 付け根) ─ 右すね(Joint: ひざ) ─ 右足(Joint: 足首)
//
//   ■アンカー (anchor / anchorNormal)
//     回転の中心。モデルのローカル座標で持つので、モデルの原点がどこにあっても、
//     モデルがどの向きで作られていても関係なく、置いた場所を中心に回る。
//     エディタでは、選択中のオブジェクトの Game View に出る丸をドラッグすると、
//     モデルの面の上をなめらかに滑って動く (面から外れた所に持っていっても、一番近い面に吸い付く)。
//     anchorNormal はその点での面の向き (axisSpace = Surface のときの軸に使う)。
//
//   ■回転 (angle, 度)
//     jointType : Ball  = 3 軸とも回る (肩・股関節)
//                 Hinge = hingeAxis の 1 軸だけ回る (ひじ・ひざ)
//                 Fixed = 回らない (くっつけるだけ)
//     axisSpace : Parent  = 親の向きの X / Y / Z 軸で回る (モデルの向きに左右されない。普通はこれ)
//                 Surface = アンカーの面の向きを Y 軸にした軸で回る
//     useLimits : minAngle ～ maxAngle に制限する (ひざが逆に曲がらないように など)
//     followSpeed : angle を変えたとき、どれだけ速く追いつくか (0 = すぐ。5 くらいでなめらか)
//
//   ■当たり判定と重力
//     関節の部品 (足など) に付けたコライダーは、一番近い親の Rigidbody の体の一部として扱われる。
//     足が床に着けば体ごと押し上げられ、接地 (IsGrounded) になる。体だけ落ちる・自分の足とぶつかる ことは無い。
//
//   ■コードから
//     joint->SetAngle({ 30.0f, 0.0f, 0.0f });   // 目標の角度 (度)
//     joint->SetHingeAngle(45.0f);               // Hinge の角度
//     joint->SnapToTarget();                     // 追いつくのを待たずに、すぐその角度にする
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    class JointComponent final : public Component {
    public:
        enum class Type { Ball, Hinge, Fixed };

        void Start() override;
        void Update(float dt) override;
        void LateUpdate(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        // ---- 角度 (度) ----
        void SetAngle(const Vector3& degrees) { angle_ = degrees; }
        const Vector3& GetAngle() const { return angle_; }          // 目標
        const Vector3& GetCurrentAngle() const { return current_; } // 今 (followSpeed で追いかけている途中の値)
        void SetHingeAngle(float degrees);
        float GetHingeAngle() const;
        void SnapToTarget();

        // ---- アンカー (モデルのローカル座標) ----
        const Vector3& GetAnchor() const { return anchor_; }
        const Vector3& GetAnchorNormal() const { return anchorNormal_; }
        void SetAnchor(const Vector3& point, const Vector3& normal) { anchor_ = point; anchorNormal_ = normal; }

        Type GetType() const;
        int GetHingeAxis() const { return HingeAxisIndex(); }   // 0 = X, 1 = Y, 2 = Z
        // type と制限を守った角度にする
        Vector3 Constrain(const Vector3& degrees) const;
        // degrees の角度のときの関節の状態 (SceneObjectData::joint に入れる値)
        SceneObjectData::JointState MakeState(const Vector3& degrees) const;

    private:
        static const std::vector<std::string>& Types();
        static const std::vector<std::string>& AxisSpaces();
        static const std::vector<std::string>& Axes();
        int HingeAxisIndex() const;
        void WriteState();

        std::string type_ = "Ball";
        Vector3 anchor_{ 0.0f, 0.0f, 0.0f };
        Vector3 anchorNormal_{ 0.0f, 1.0f, 0.0f };
        std::string axisSpace_ = "Parent";
        std::string hingeAxis_ = "X";
        Vector3 angle_{ 0.0f, 0.0f, 0.0f };
        bool useLimits_ = false;
        Vector3 minAngle_{ -90.0f, -90.0f, -90.0f };
        Vector3 maxAngle_{ 90.0f, 90.0f, 90.0f };
        float followSpeed_ = 0.0f;

        Vector3 current_{ 0.0f, 0.0f, 0.0f };   // 実行時の状態
    };

} // namespace EGGEngine
