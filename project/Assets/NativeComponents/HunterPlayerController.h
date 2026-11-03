#pragma once
// ============================================================
// HunterPlayerController : モンキーハンターのプレイヤー (太刀)
//
//   ■操作
//     A / D (左スティック)      : 移動
//     スペース (A ボタン)       : 移動中ならローリング (前転。無敵時間あり)。止まっているときは押している間しゃがむ
//     U (Y)  : 攻撃1 縦斬り       I (B) : 攻撃2 突き        O (RT) : 攻撃3 鬼刃斬り
//     U + I 同時押し             : 切り払いながら後ろへ下がる
//     強化中に O + U 同時押し     : 突進突き (溜めてから踏み込む) → 当たれば飛び上がる → 空中で攻撃ボタンで兜割り
//                                 (O を押しっぱなしのまま U でも出る。飛び上がって何も押さなければその場に着地)
//                                 兜割りを振り終えると強化状態が終わる
//     技のつながりは HunterCombo.h を参照。締めの技 (1>1>1 の 3 回目、切り上げ) の後は、体勢を戻すまでローリングだけできる
//
//   ■後隙と回避 (モンハン式)
//     後隙 (次の攻撃が出せるまで) の間は攻撃できない。ローリングだけは後隙が終わる evadeLead 秒前から出せる
//     (攻撃判定が出ている間は出せない)。ローリングの後のローリングも同じ
//
//   ■スタミナ
//     ローリングで rollStaminaCost 使う。足りないとローリングできない (止まってスペースのしゃがみは使わない)。
//     ローリングが終わって staminaRegenDelay 秒たつと、staminaRegen / 秒 で回復する。staminaFill に UIImage を指定するとバーになる
//     (staminaFill に UIGauge も付けて max / data を "Hunter Stamina" にすると、画像を切り取るゲージになる。色だけここで変える)
//
//   ■鬼刃ゲージ
//     攻撃1・攻撃2 が当たると溜まる。2/3 以上で攻撃3 を出すと大きな横なぎをして強化状態に入る (2/3 使う。残りは残る)。
//     強化状態 : 攻撃力が上がる (enhancedDamageScale 倍)、刀が赤くなる、3+1 で突進突きが出せる。enhancedDuration 秒続く
//
//   ■回復薬 (アイテム)
//     持っている数・ボタン・回復量は C# のスクリプト (Assets/Scripts/HunterItemPouch.cs) が決める。
//     スクリプトから "Hunter.UseItem" のイベントが届くと、飲めるなら飲み始める (腰の袋から取り出す → 口元へ → 飲む → しまう)。
//       飲み始めた : "Hunter.ItemStart"  / 今は飲めない : "Hunter.ItemBusy"
//       飲み込んだ瞬間 : "Hunter.ItemDrink" (スクリプトがここで "Player.Heal:<割合>" を出して回復する)
//       飲み終わった : "Hunter.ItemEnd"  / 被弾して中断 : "Hunter.ItemCancel"
//     飲んでいる間も歩ける (drinkMoveScale 倍の速さ)。攻撃・ローリング・しゃがみはできない。
//     heldPotion : 手に持つ回復薬のモデル (Torso の子。非表示にしておく。位置・向きは毎フレームここで決める)
//
//   ■ロックオン
//     スクリプト (Assets/Scripts/HunterLockOn.cs) から "Hunter.LockOn:<オブジェクトの番号>" が届くとロックオンする (0 で解除)。
//     ロックオン中は、止まっているときと技の出だし (方向を入れていないとき) に相手の方を向く。
//     lockMarker : 相手に重ねて出す UI (照準)。相手が消えたら解除して "Hunter.LockLost" を出す
//
//   ■被弾 (TakeHit。BossFightPlayerHealth から呼ばれる)
//     攻撃してきた相手と反対へ吹き飛ぶ → 倒れる → 起き上がる。その間は操作できず、やられ判定も消える
//
//   ■ステージの端
//     stageMinX < stageMaxX のとき、X をその範囲に収める (ステージの外へ出ない)
//
//   ■当てたときの手応え
//     hitSpark / hitFlash (ParticleEmitter) を当たった所へ動かして出す。
//     hitEffect (HitEffect 付きの UI のひな形。非表示にしておく) を複製して、画面に閃光と光の筋を重ねる。
//     damageText (DamagePopup 付きの UIText のひな形。非表示にしておく) を複製して、ダメージの数字を出す。
//     数字の位置を画面に直すのに camera (CameraComponent) を使う
//
//   ■体 (関節で組んだモデル。子オブジェクトを名前で探す)
//     HunterRig (向き・大きさ) → HunterRoll (前転の回転) → HunterGround (地面) → HunterRoot (腰)
//       → Torso (胴体の傾き) → Neck / L_,R_Shoulder → _ArmRoll → _Elbow / L_,R_Hip → _Knee → _Ankle / SwordPivot
//     ・足は IK : 姿勢で決めた地面の上の位置に足の裏を置くように、太もも・ひざ・足首の角度を計算する
//     ・腕は IK : 両手が刀の持ち手 (根元) に付いていくように、肩・ひじの角度を計算する (右手がつば側、左手が柄の端側。体の正面で持つ)
//     ・刀の振り・体の傾き・踏み込みは、技ごとのキー (HunterCombo.h) を時間で補間する
//
//   ■そのほかの子
//     hurtbox / hurtboxCrouch : やられ判定 (タグ Player のトリガー)。ローリングの無敵中は消える
//     hitFront / hitThrust / hitWide / hitHelm / hitSweep : 攻撃判定 (HunterBlade 付きのトリガー)。配置データの X は右向きのときの値
//     gaugeFill / enhancedFrame / enhancedTimeFill : 鬼刃ゲージの UI (UIImage)
//       gaugeFill / enhancedTimeFill に UIGauge も付けると、画像を切り取るゲージになる (太刀の形のゲージ : WeponGauge / WeponBuffGauge)。
//         gaugeFill        : max / data = "Hunter Spirit"   (鬼刃ゲージ)
//         enhancedTimeFill : max / data = "Hunter Enhanced" (強化状態の残り時間。強化中だけ見える)
//       画像の中でゲージが描かれている横の範囲は、UIGauge の fillStart / fillEnd で合わせる
//
//   ■ボタンの説明 (画面左下の操作ガイド)
//     次にそのボタンを押すと出る技の名前を、comboGuideEvent (初期値 "HUD.Combo") のイベントで出す。
//       "<comboGuideEvent>.Y:<技の名前>"  (攻撃1。縦斬り 2 回の後は「逆袈裟」、突きの後は「切り上げ」)
//       "<comboGuideEvent>.B:<技の名前>"  (攻撃2。突きの後は「切り上げ」)
//       "<comboGuideEvent>.RT:<技の名前>" (攻撃3。鬼刃ゲージが 2/3 以上なら「強化一閃」)
//     UIText の bindEvent にこの名前を書けば、文字が変わる (変わったときと、1 秒ごとに出し直す)。
//     名前は左揃えで見えるよう、全角の空白で 4 文字にそろえて出す (UIText は文字の真ん中を位置に置くため)
// ============================================================
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/UI/UIGauge.h"
#include "Assets/NativeComponents/HunterCombo.h"
#include "Assets/NativeComponents/MonsterHealth.h"

namespace EGGEngine {

    class JointComponent;

    class HunterPlayerController final : public Component {
    public:
        // 体の姿勢 (モデルの単位・度。地面の空間で、前 = -Z)
        struct Pose {
            float rootY;                    // 腰の高さ
            float lean, head;               // 胴体の傾き (マイナスで前かがみ)・顔の上下
            float frontZ, frontLift, frontPitch;    // 前の足の裏の位置 (前後・高さ)・つま先の角度
            float backZ, backLift, backPitch;       // 後ろの足
            float swordAngle, swordSweep, swordReach;
            float handWeight = 0.0f;                // 1 で手を (handX, handY, handZ) に置く (胴体の空間)。0 で刀の角度から決める
            float handX = 0.0f, handY = 0.0f, handZ = 0.0f;
        };

        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;
        // スクリプトからの指示 (回復薬・ロックオン)
        void OnEvent(const std::string& name, GameObject sender) override;

        // HunterBlade (攻撃判定) から呼ばれる : 攻撃が target に当たった
        void OnBladeHit(GameObject blade, GameObject target);
        // 敵の攻撃を受けた : attackerX と反対の向きへ吹き飛ぶ
        void TakeHit(float attackerX);
        bool IsKnocked() const { return state_ == State::Knocked; }
        bool IsDrinking() const { return drinking_; }
        bool IsLockedOn() const { return lockTargetId_ != 0; }

        float GetGauge() const { return gauge_; }
        float GetStamina() const { return stamina_; }
        bool IsEnhanced() const { return enhanced_; }
        Hunter::Move GetMove() const { return state_ == State::Attack ? move_ : Hunter::Move::None; }

    private:
        enum class State { Ground, Crouch, Roll, Attack, Knocked, Defeated };

        bool Init();
        bool InitRig();
        JointComponent* FindJoint(const char* name, GameObject* outObject = nullptr);

        void ReadInput(float& moveX, bool& rollPressed, bool& rollHeld);
        bool CanAct() const;
        bool CanEvade() const;
        void UpdateStamina(float dt);
        void TryConsumeBuffer(float moveX);
        void StartMove(Hunter::Move move, float moveX, bool allowTurn);
        void StartRoll(float direction);
        void EndAction();
        void UpdateAttack(float dt);
        void UpdateRoll(float dt);
        void UpdateKnock(float dt);
        void SpawnHitFeedback(GameObject blade, GameObject target, float damage);
        // 兜割りの着地 : 赤い一閃を出す / 捕まえた相手に連続ヒットの 1 回分を当てる
        void SpawnHelmSlash();
        void HelmSlashHit(int index);
        void UpdateGround(float dt, float moveX, bool rollPressed, bool rollHeld);
        void UpdateGravity(float dt);
        void UpdateHitbox(float dt);
        void UpdateHurtboxes();
        void UpdateUI();
        void UpdateComboGuide(float dt);    // 画面左下のボタンの説明 (次に出る技の名前) をイベントで出す
        // ---- 回復薬 ----
        bool StartDrink();
        void UpdateDrink(float dt);
        void CancelDrink();
        // 飲む動きの t 秒の、左手の位置 (胴体の空間)・瓶の傾き (度)・手を刀から離す割合・顔の上下・体の傾き
        struct DrinkFrame { Vector3 hand; float tilt = 0.0f; float weight = 0.0f; float head = 0.0f; float lean = 0.0f; float headWeight = 0.0f; bool potion = false; };
        DrinkFrame SampleDrink(float t, const Vector3& mouth) const;
        // ---- ロックオン ----
        void UpdateLockOn(float dt);
        bool LockTargetX(float& outX) const;
        void SetHitbox(Hunter::Hitbox hitbox, bool active);
        uint32_t HitboxId(Hunter::Hitbox hitbox) const;

        // ---- 体 ----
        static Pose StancePose(float lean, float lunge, float crouch);
        static Pose FromKey(const Hunter::BladeKey& key);
        static Pose Lerp(const Pose& a, const Pose& b, float t);
        void UpdateBody(float dt, float walked);
        struct Gait { float duty, stride, lift, lean, rootY, bob; };
        static Gait MakeGait(float speed);
        static void FootOnGait(const Gait& gait, float phase, float& z, float& lift, float& pitch);
        void ApplyPose(const Pose& pose, float rollAngle, float rollWeight, float spin, float dt);
        void SolveLeg(int index, const Matrix4x4& groundToTorso, float z, float lift, float pitch, float lean);
        void SolveArm(int index, const Vector3& gripWorld, const Matrix4x4& worldToTorso);
        Vector3 KeepSwordClear(const Vector3& mid, const Matrix4x4& worldToTorso);

        bool IsBlocked(const Vector3& position) const;
        bool MoveAxis(Vector3& position, int axis, float amount) const;
        float MoveX(float amount);

        static float Smooth01(float t);
        static Vector3 GripPosition(float swordAngle);

        // ---- 設定 : 参照 ----
        uint32_t hurtboxId_ = 0, hurtboxCrouchId_ = 0;
        uint32_t hitFrontId_ = 0, hitThrustId_ = 0, hitWideId_ = 0, hitHelmId_ = 0;
        uint32_t gaugeFillId_ = 0, enhancedFrameId_ = 0, enhancedTimeFillId_ = 0;
        uint32_t staminaFillId_ = 0;
        uint32_t hitSweepId_ = 0;
        uint32_t hitSparkId_ = 0, hitFlashId_ = 0, hitEffectId_ = 0, damageTextId_ = 0, cameraId_ = 0;
        uint32_t helmSlashEffectId_ = 0;    // 兜割りの赤い一閃 (HitEffect のひな形)
        uint32_t heldPotionId_ = 0, lockMarkerId_ = 0;
        // ---- 設定 : 入力 ----
        uint8_t leftKey_ = DIK_A;
        uint8_t rightKey_ = DIK_D;
        uint8_t rollKey_ = DIK_SPACE;
        uint8_t attack1Key_ = DIK_U;
        uint8_t attack2Key_ = DIK_I;
        uint8_t attack3Key_ = DIK_O;
        bool useGamePad_ = true;
        float simultaneousWindow_ = 0.08f;  // 同時押しとみなす時間差
        float inputBuffer_ = 0.45f;         // 先行入力を覚えておく時間
        // ---- 設定 : 動き ----
        float moveSpeed_ = 4.5f;
        float gravity_ = 25.0f;
        Vector3 bodyHalfExtents_{ 0.3f, 0.75f, 0.3f };
        bool useSceneColliders_ = true;
        float rollDistance_ = 3.2f;
        float rollDuration_ = 0.62f;
        float helmLeapSpeed_ = 10.0f;       // 兜割りで飛び上がる速さ
        float evadeLead_ = 0.12f;           // 後隙が終わる (攻撃できるようになる) この秒数前からローリングできる
        float stageMinX_ = 0.0f;            // ステージの端 (min < max のときだけ使う)
        float stageMaxX_ = 0.0f;
        // ---- 設定 : 被弾 ----
        float knockbackSpeed_ = 7.0f;       // 吹き飛ぶ横の速さ
        float knockbackUp_ = 7.5f;          // 吹き飛ぶ上の速さ
        float knockDownTime_ = 0.55f;       // 着地してから起き上がるまで (秒)
        // ---- 設定 : スタミナ ----
        float maxStamina_ = 100.0f;
        float rollStaminaCost_ = 25.0f;     // ローリング 1 回で使う量
        float staminaRegen_ = 35.0f;        // 1 秒で回復する量
        float staminaRegenDelay_ = 0.4f;    // ローリングが終わってから回復し始めるまで (秒)
        // ---- 設定 : 攻撃 ----
        float attackSpeed_ = 0.72f;         // 技の速さ (1 = 表の時間どおり。小さいほどゆっくり振る)
        float attackScale_ = 1.0f;          // 全部の技の威力に掛ける
        float enhancedDamageScale_ = 1.3f;
        float enhancedDuration_ = 45.0f;
        float startGauge_ = 0.0f;
        // 縦斬りの踏み込み : 振りかぶる瞬間に前 (向いている方) を押していれば forward、押していなければ neutral だけ進む
        float verticalStepForward_ = 1.4f;  // 2 歩ぶん
        float verticalStepNeutral_ = 0.1f;  // ほぼその場
        // ---- 設定 : 回復薬 ----
        float drinkDuration_ = 2.0f;        // 取り出してから刀を持ち直すまで (秒)
        float drinkMoveScale_ = 0.45f;      // 飲んでいる間の歩く速さ (moveSpeed に掛ける)
        float potionScale_ = 0.3f;          // 手に持つ瓶の大きさ
        // ---- 設定 : ボタンの説明 ----
        std::string comboGuideEvent_ = "HUD.Combo";     // 空なら出さない

        // ---- 実行時の状態 ----
        State state_ = State::Ground;
        Hunter::Move move_ = Hunter::Move::None;
        float moveTime_ = 0.0f;
        float time_ = 0.0f;
        float facing_ = 1.0f;
        float verticalVelocity_ = 0.0f;
        bool grounded_ = false;
        float gauge_ = 0.0f;
        float stamina_ = 100.0f;
        float staminaRegenWait_ = 0.0f;
        bool enhanced_ = false;
        float enhancedTime_ = 0.0f;
        bool enteredEnhancedThisMove_ = false;
        float hitStop_ = 0.0f;
        bool hitConfirmed_ = false;
        float hitConfirmTime_ = 0.0f;
        float multiHitTimer_ = 0.0f;
        // 兜割りの着地 : 捕まえた相手 (MonsterHealth の付いたオブジェクト) と、一閃の位置
        uint32_t helmTargetId_ = 0;
        uint32_t helmFallTargetId_ = 0;     // 落ちながら斬ったときに当たった相手 (着地の判定が入り直さないときの予備)
        Vector3 helmPoint_{};
        bool helmSlashSpawned_ = false;
        Hunter::Hitbox activeHitbox_ = Hunter::Hitbox::None;
        Hunter::Command buffered_ = Hunter::Command::None;
        float bufferTime_ = 0.0f;
        float inputX_ = 0.0f;               // このフレームの左右の入力 (-1〜1)
        // 縦斬りの踏み込み (振りかぶる瞬間に決める)
        bool stepDecided_ = false;
        float stepDistance_ = 0.0f;
        bool stepLegs_ = false;             // 2 歩踏み込むとき、足を送る動きを付ける
        float rollDirection_ = 1.0f;
        float knockDirection_ = 1.0f;
        bool knockLanded_ = false;
        float knockLandTime_ = 0.0f;
        float defeatTime_ = 0.0f;
        bool questEnding_ = false;
        float walkPhase_ = 0.0f;           // 足の運びの周期 (0 〜 1。0.5 ずれて反対の足)
        float gaitSpeed_ = 0.0f;           // 足の運びに使う速さ (0 〜 1、滑らかにした値)
        float walkAmount_ = 0.0f;           // 歩きの姿勢の混ざり具合
        float airAmount_ = 0.0f;            // 空中の姿勢の混ざり具合
        bool previousRightTrigger_ = false;
        Hunter::InputCombiner combiner_;
        Pose pose_{};
        Pose actionStartPose_{};            // 技 / ローリングを始めたときの姿勢 (ここから滑らかにつなぐ)
        float rigYaw_ = -90.0f;

        // 回復薬
        // ボタンの説明 (最後に出した文字 : Y / B / RT)
        std::string comboGuideText_[3];
        float comboGuideResend_ = 0.0f;
        bool drinking_ = false;
        float drinkTime_ = 0.0f;
        bool drinkGulped_ = false;          // 飲み込んだ ("Hunter.ItemDrink" を出した)
        bool pendingUseItem_ = false;       // スクリプトから頼まれた (次の Update で答える)
        float drinkHandWeight_ = 0.0f;      // 今のフレームの、左手を刀から離している割合 (UpdateBody → ApplyPose)
        // ロックオン
        uint32_t lockTargetId_ = 0;
        float lockTime_ = 0.0f;
        // スタミナのゲージ (UIGauge 用)
        std::unique_ptr<UIGauge::Max> staminaMaxSource_;
        std::unique_ptr<UIGauge::Data> staminaSource_;
        bool staminaGaugeMode_ = false;     // staminaFill が UIGauge (切り取るゲージ) のとき
        // 鬼刃ゲージ / 強化の残り時間 (UIGauge 用)
        std::unique_ptr<UIGauge::Max> spiritMaxSource_, enhancedMaxSource_;
        std::unique_ptr<UIGauge::Data> spiritSource_, enhancedSource_;
        bool spiritGaugeMode_ = false, enhancedGaugeMode_ = false;
        GameObject spiritFillObject_;
        GameObject staminaFillObject_;

        bool ready_ = false;
        bool rigReady_ = false;
        struct Home { uint32_t id; Vector3 position; };
        std::vector<Home> homes_;           // 攻撃判定の配置 (右向きのときの位置)
        Vector3 HomeOf(uint32_t id) const;
        UIFillBar gaugeBar_, enhancedBar_, staminaBar_;

        // ---- 体の部品 ----
        GameObject rig_, roll_, ground_, root_, torso_, swordPivot_, swordNormal_, swordSpirit_, headMesh_;
        JointComponent* torsoJoint_ = nullptr;
        JointComponent* neckJoint_ = nullptr;
        struct Arm { GameObject shoulder; JointComponent* pitch = nullptr; JointComponent* roll = nullptr; JointComponent* elbow = nullptr; };
        struct Leg { GameObject hip; JointComponent* hipJoint = nullptr; JointComponent* knee = nullptr; JointComponent* ankle = nullptr; };
        Arm arms_[2];                       // 0 = L (-X 側)、1 = R (+X 側)
        Leg legs_[2];                       // 0 = 前の脚 (L)、1 = 後ろの脚 (R)
    };

    // ============================================================
    // HunterBlade : プレイヤーの攻撃判定 (トリガー) に付ける。
    //   targetTag のオブジェクトに当たったら、親をたどって HunterPlayerController に知らせる
    // ============================================================
    class HunterBlade final : public Component {
    public:
        void OnTriggerEnter(GameObject other) override;
        void Reflect(PropertyVisitor& v) override { v.String("targetTag", targetTag_); }

    private:
        std::string targetTag_ = "Enemy";
    };

} // namespace EGGEngine
