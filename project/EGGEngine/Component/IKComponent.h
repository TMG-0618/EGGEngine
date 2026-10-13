#pragma once
// ============================================================
// IK : 足や手の先 (エフェクタ) を目標の位置に届かせるように、親の Joint の角度を自動で決める
//
//   ・付ける場所 : 先端の部品 (足・手など)。その親をたどった Joint (ひざ・股関節 など) を chainLength 個動かす
//                  (includeSelf を ON にすると、先端自身の Joint も動かす)
//   ・effector   : 先端の、目標に届かせたい点 (モデルのローカル座標。足の裏・指先など)。
//                  エディタでは、Game View の水色の丸をドラッグすると、モデルの面の上を滑って動く
//   ・targetMode :
//       Object : target のオブジェクトの位置 (+ targetOffset) に届かせる (物をつかむ・指さす など)
//       Ground : 足の真下の地面 (トリガーでないコライダー) に足を着ける。坂や段差でも足が浮いたり埋まったりしない。
//                rayHeight だけ上から下へ調べ、maxDrop より下には伸ばさない。footOffset だけ地面から浮かせる
//   ・weight     : IK の効き具合 (0 = アニメーションのまま、1 = 完全に目標へ)
//
//   ・Joint の type / 制限 (useLimits) を守って解くので、ひざが逆に曲がるなどは制限で防げる
//   ・アニメーション (TransformAnimation の関節キー) と一緒に使える。
//     毎フレーム、アニメーションの姿勢から出発して目標に近づけるので、歩きアニメの足を地面に合わせる といった使い方ができる
//   ・Play 中だけ動く
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    class JointComponent;

    class IKComponent final : public Component {
    public:
        void Start() override;
        void LateUpdate(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        const Vector3& GetEffector() const { return effector_; }
        void SetEffector(const Vector3& point) { effector_ = point; }
        void SetWeight(float weight) { weight_ = weight; }
        float GetWeight() const { return weight_; }
        // targetMode = Object のときの目標を、コードから直接ワールド座標で指定する (target より優先)
        void SetTargetPosition(const Vector3& world) { overrideTarget_ = true; targetPosition_ = world; }
        void ClearTargetPosition() { overrideTarget_ = false; }
        // 最後に目標へ届いたか (Ground で地面が見つからなかったときなどは false)
        bool IsReached() const { return reached_; }

    private:
        static const std::vector<std::string>& TargetModes();

        // 動かす Joint を、先端から根元の順に集める
        void CollectChain();
        // 今の Joint の状態での、エフェクタのワールド座標
        Vector3 EffectorWorld() const;
        // 目標のワールド座標。見つからなければ false
        bool FindTarget(Vector3& out);

        int chainLength_ = 2;
        bool includeSelf_ = false;
        std::string targetMode_ = "Object";
        uint32_t target_ = 0;
        Vector3 targetOffset_{ 0.0f, 0.0f, 0.0f };
        Vector3 effector_{ 0.0f, 0.0f, 0.0f };
        float weight_ = 1.0f;
        int iterations_ = 12;
        float tolerance_ = 0.01f;
        float rayHeight_ = 1.0f;
        float maxDrop_ = 1.0f;
        float footOffset_ = 0.0f;

        // 実行時の状態
        struct Link { GameObject object; JointComponent* joint = nullptr; };
        std::vector<Link> chain_;
        bool overrideTarget_ = false;
        Vector3 targetPosition_{ 0.0f, 0.0f, 0.0f };
        bool reached_ = false;
    };

} // namespace EGGEngine
