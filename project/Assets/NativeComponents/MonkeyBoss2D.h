#pragma once
// ============================================================
// MonkeyBoss2D : ジョイントで組んだモンキーを、XY 2D アクションのボスとして動かす
//
//   ・付ける場所 : ボスの親オブジェクト (BehaviorTreeAgent と同じオブジェクト)。
//                  子に「MonkeyRig (向き・大きさ) → Monkey (腰の位置) → Body / Head / L_UpperArm …」を置く
//                  (resources/scenes/MonkeyPose.scene.json と同じ組み方。名前で探す)
//   ・BehaviorTreeAgent の AI.* イベントで行動する
//       FarObserve / CloseObserve / ApproachMelee : 歩いて距離を調整 (ナックルウォーク)
//       Slam    (Melee)       : 膝を少し伸ばして腕を頭上へ → 前に叩きつける
//       Jump    (Shoot)       : しゃがんで → 膝を伸ばして飛び上がり → プレイヤーの頭上から降ってくる
//       Dash    (Charge)      : 牛のように地面を手で 2 回ひっかく → 身をかがめて → 四つ足で突進 → 滑って止まる
//       Scratch               : 右・左・右と三連続でひっかく。ひっかくたびに前進する
//   ・アニメーションは「姿勢 (各関節の角度) のキー」を時間で補間して、子の JointComponent に毎フレーム渡す。
//     足の裏は地面に固定するように腰 (Monkey) の位置を自動で合わせるので、膝を伸ばすと体が持ち上がる
//   ・攻撃判定 (TriggerEvent 付きの子) は、攻撃の当たる時間だけ有効にし、ボスの向きに合わせて左右に置き直す
//   ・足場 : 真下のコライダー (トリガー以外。円柱の床など) をレイで探して、その上に立つ。
//            足場の外へは歩かない・突進しない。飛びかかりの着地点も足場の上に限る
//            (足場のコライダーが 1 つも見つからないシーンでは、置いた高さのまま動く)
//   ・MonsterHealth の "Monster.Defeated" (自分が送り主) を受けると、倒れて動かなくなる
//   ・下がりすぎない (FarObserve で距離を取るとき) :
//       retreatLimit   : 攻撃と攻撃の間に下がれる合計の距離。使い切ったら、もう下がらずに攻撃に出る
//       pressureRange  : 下がっている最中にプレイヤーがこの距離まで詰めてきたら、pressureDelay 秒ためらってから反撃する
//       端に追い詰められて下がれないときも反撃する
//       反撃 : 近ければ叩きつけ / 三連ひっかき (交互)、少し離れていれば突進、遠ければ飛びかかり
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    class JointComponent;

    class MonkeyBoss2D final : public Component {
    public:
        // 体の姿勢。横から見た角度 (度)。腕・脚は真下を 0 として、前に振ると +
        //   body : 胴体の傾き (- で前かがみ)   head : 顔の上下 (+ で上を向く。0 で正面)
        //   thigh / shin / foot : 太もも・すね・足 (足は 0 で地面と平行)
        //   arm / elbow / hand  : 上腕・ひじの曲げ (前腕の、上腕からの角度)・手 (0 で地面と平行)
        struct Pose {
            float body, head, thigh, shin, foot;
            float armL, elbowL, handL, armR, elbowR, handR;
        };

        void Start() override;
        void Update(float dt) override;
        void OnEvent(const std::string& event, GameObject sender) override;
        void Reflect(PropertyVisitor& v) override;

    private:
        enum class Mode { Idle, FarObserve, CloseObserve, ApproachMelee, Slam, Jump, Dash, Scratch, Defeated };
        enum class Ease { Smooth, In };
        struct Key { float time; const Pose* pose; Ease ease; };   // pose = nullptr : 攻撃を始めたときの姿勢

        // ---- 準備 ----
        bool InitRig();
        JointComponent* FindJoint(const char* name);

        // ---- 行動 ----
        void BeginAttack(Mode mode);
        void UpdateMove(float dt);
        void UpdateIdlePose(float dt, float moved);
        bool IsAttacking() const { return mode_ == Mode::Slam || mode_ == Mode::Jump || mode_ == Mode::Dash || mode_ == Mode::Scratch; }
        void UpdateAttack(float dt);
        void EndAttack();
        // 倒された : その場で苦しんで倒れ始める (何度呼んでもよい)
        void BeginDefeat();
        // 下がっている最中に詰められた・追い詰められた : 距離に合った攻撃で反撃する
        void CounterAttack(float distance);

        // ---- アニメーション ----
        static Pose Lerp(const Pose& a, const Pose& b, float t);
        static Pose Sample(const std::vector<Key>& keys, float time, const Pose& start);
        static const std::vector<Key>& Track(Mode mode);
        void ApplyPose(const Pose& pose);
        Vector3 SoleInRig() const;
        void PlantFeet();
        void UpdateFacing(float dt);

        // ---- 攻撃判定 ----
        void SetHitbox(uint32_t id, bool active);
        void DisableAllHitboxes();

        float TargetX() const;
        float FacingToTarget() const;
        void MoveX(float dx);
        // x の真下の足場の上で、ボスの原点が来る高さ。足場が無ければ false
        bool FindGroundY(float x, float& outY);

        // ---- 設定 ----
        uint32_t targetId_ = 0;
        uint32_t slamHitboxId_ = 0;
        uint32_t scratchHitboxId_ = 0;
        uint32_t bodyHitboxId_ = 0;
        uint32_t shockwaveHitboxId_ = 0;
        float closeRange_ = 3.8f;           // CloseObserve で近づく距離
        float meleeApproachRange_ = 2.6f;   // ApproachMelee で近づく距離
        float slamRange_ = 4.2f;            // これより遠いと叩きつけずに近づく
        float scratchRange_ = 5.0f;
        float dashRange_ = 14.0f;
        float jumpRange_ = 18.0f;
        float closeSpeed_ = 4.2f;
        float farSpeed_ = 3.2f;
        float farMinDistance_ = 9.0f;
        float farMaxDistance_ = 13.0f;
        float dashSpeed_ = 15.0f;
        float jumpHeight_ = 5.5f;
        float scratchLunge_ = 1.1f;         // ひっかき 1 回ごとに前進する距離
        float groundOffset_ = 1.0f;         // ボスの原点から足の裏までの高さ (MonkeyRig を置いた高さ)
        float arenaMinX_ = 1.5f;
        float arenaMaxX_ = 62.5f;
        float animationSpeed_ = 1.0f;       // アニメーション全体の速さ (1 = 普通)
        float retreatLimit_ = 5.0f;         // 攻撃と攻撃の間に下がれる合計の距離
        float pressureRange_ = 4.5f;        // 下がっている最中に、これより近づかれたら反撃
        float pressureDelay_ = 0.3f;        // 詰められてから反撃するまでのためらい (秒)

        // ---- 実行時の状態 ----
        Mode mode_ = Mode::Idle;
        float modeTime_ = 0.0f;             // 移動の残り時間
        float attackTime_ = 0.0f;           // 攻撃の経過時間 (アニメーションの時間)
        float time_ = 0.0f;
        float walkPhase_ = 0.0f;
        float facing_ = -1.0f;              // -1 = 左 (-X) を向く、+1 = 右
        float yaw_ = 90.0f;                 // MonkeyRig の Y 回転 (度)
        float baseY_ = 0.0f;
        float lockedZ_ = 0.0f;
        float jumpFromX_ = 0.0f;
        float jumpToX_ = 0.0f;
        float jumpFromY_ = 0.0f;
        float jumpToY_ = 0.0f;
        float retreated_ = 0.0f;            // 前の攻撃から下がった合計の距離
        float pressureTime_ = 0.0f;         // 下がっている最中に詰められている時間
        float stuckTime_ = 0.0f;            // 下がりたいのに下がれない (端・足場の切れ目) 時間
        int counterCount_ = 0;              // 反撃の回数 (近いときの技を交互にする)
        bool groundChecked_ = false;
        bool hasGround_ = false;            // 足場が見つかったか (見つからなければ高さは固定)
        Pose pose_{};
        Pose startPose_{};                  // 攻撃を始めたときの姿勢 (ここから補間する)

        bool rigReady_ = false;
        bool cinematicHold_ = false;
        GameObject rig_;                    // MonkeyRig : 向き (Y 回転) と大きさ
        GameObject root_;                   // Monkey    : 腰の位置 (足を地面に付けるために動かす)
        GameObject footL_, footR_;
        Vector3 restSole_{};                // 休みの姿勢での足の裏の位置 (MonkeyRig の空間)
        struct Limb { JointComponent* upper = nullptr; JointComponent* fore = nullptr; JointComponent* hand = nullptr;
                      JointComponent* thigh = nullptr; JointComponent* shin = nullptr; JointComponent* foot = nullptr; };
        JointComponent* body_ = nullptr;
        JointComponent* head_ = nullptr;
        Limb left_, right_;
        struct HitboxHome { uint32_t id; Vector3 position; };
        std::vector<HitboxHome> hitboxHomes_;
    };

} // namespace EGGEngine
