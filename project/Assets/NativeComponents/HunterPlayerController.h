#pragma once
// ============================================================
// HunterPlayerController : モンキーハンターのプレイヤー (太刀)
//
//   ■操作
//     A / D (左スティック)      : 移動
//     スペース (A ボタン)       : 移動中ならローリング (無敵時間あり)。止まっているときは押している間しゃがむ
//     U (Y)  : 攻撃1 縦斬り       I (B) : 攻撃2 突き        O (RT) : 攻撃3 鬼刃斬り
//     U + I 同時押し             : 切り払いながら後ろへ下がる
//     強化中に O + U 同時押し     : 突進突き → 当たれば飛び上がって兜割り
//     技のつながりは HunterCombo.h を参照 (攻撃3・同時押し・ローリングはどの技の後からでもつながる)
//
//   ■鬼刃ゲージ
//     攻撃1・攻撃2 が当たると溜まる。2/3 以上で攻撃3 を出すと大きな横なぎをして強化状態に入る (2/3 使う。残りは残る)。
//     強化状態 : 攻撃力が上がる (enhancedDamageScale 倍)、刀が赤くなる、3+1 で突進突きが出せる。enhancedDuration 秒続く
//
//   ■組み方 (シーンの子オブジェクト)
//     body          : 見た目のモデル (ローリングで回る・しゃがむと縮む)
//     hurtbox       : やられ判定 (タグ Player のトリガー)。ローリングの無敵中は消える
//     hurtboxCrouch : しゃがみ中のやられ判定 (低い)
//     swordPivot    : 刀の持ち手 (ここを回して振る)。子に swordNormal / swordSpirit (強化中の赤い刀)
//     hitFront / hitThrust / hitWide / hitHelm : 攻撃判定 (HunterBlade 付きのトリガー。技ごとに使い分ける)
//     gaugeFill / enhancedFrame / enhancedTimeFill : 鬼刃ゲージの UI (UIImage)
//   左右の向きは、子の位置の X を反転して表す (配置データの X は「右を向いているとき」の値)
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Input/Input.h"
#include "Assets/NativeComponents/HunterCombo.h"
#include "Assets/NativeComponents/MonsterHealth.h"

namespace EGGEngine {

    class HunterPlayerController final : public Component {
    public:
        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        // HunterBlade (攻撃判定) から呼ばれる : 攻撃が target に当たった
        void OnBladeHit(GameObject blade, GameObject target);

        float GetGauge() const { return gauge_; }
        bool IsEnhanced() const { return enhanced_; }
        Hunter::Move GetMove() const { return state_ == State::Attack ? move_ : Hunter::Move::None; }

    private:
        enum class State { Ground, Crouch, Roll, Attack };

        bool Init();
        void ReadInput(float& moveX, bool& rollPressed, bool& rollHeld);
        bool CanAct() const;
        void TryConsumeBuffer(float moveX);
        void StartMove(Hunter::Move move, float moveX, bool allowTurn);
        void StartRoll(float direction);
        void EndAction();
        void UpdateAttack(float dt);
        void UpdateRoll(float dt);
        void UpdateGround(float dt, float moveX, bool rollPressed, bool rollHeld);
        void UpdateGravity(float dt);
        void UpdateHitbox(float dt);
        void UpdateVisuals(float dt, float moveX);
        void UpdateHurtboxes();
        void UpdateUI();
        void SetHitbox(Hunter::Hitbox hitbox, bool active);
        uint32_t HitboxId(Hunter::Hitbox hitbox) const;

        bool IsBlocked(const Vector3& position) const;
        bool MoveAxis(Vector3& position, int axis, float amount) const;
        void MoveX(float amount);

        static float Smooth01(float t);

        // ---- 設定 : 参照 ----
        uint32_t bodyId_ = 0, hurtboxId_ = 0, hurtboxCrouchId_ = 0;
        uint32_t swordPivotId_ = 0, swordNormalId_ = 0, swordSpiritId_ = 0;
        uint32_t hitFrontId_ = 0, hitThrustId_ = 0, hitWideId_ = 0, hitHelmId_ = 0;
        uint32_t gaugeFillId_ = 0, enhancedFrameId_ = 0, enhancedTimeFillId_ = 0;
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
        Vector3 bodyHalfExtents_{ 0.45f, 0.6f, 0.35f };
        bool useTileCollision_ = true;
        bool useSceneColliders_ = true;
        float rollDistance_ = 3.2f;
        float rollDuration_ = 0.5f;
        float helmLeapSpeed_ = 10.0f;       // 兜割りで飛び上がる速さ
        // ---- 設定 : 攻撃 ----
        float attackScale_ = 1.0f;          // 全部の技の威力に掛ける
        float enhancedDamageScale_ = 1.3f;
        float enhancedDuration_ = 45.0f;
        float startGauge_ = 0.0f;

        // ---- 実行時の状態 ----
        State state_ = State::Ground;
        Hunter::Move move_ = Hunter::Move::None;
        float moveTime_ = 0.0f;
        float time_ = 0.0f;
        float facing_ = 1.0f;
        float verticalVelocity_ = 0.0f;
        bool grounded_ = false;
        float gauge_ = 0.0f;
        bool enhanced_ = false;
        float enhancedTime_ = 0.0f;
        bool enteredEnhancedThisMove_ = false;
        float hitStop_ = 0.0f;
        bool hitConfirmed_ = false;
        float hitConfirmTime_ = 0.0f;
        float multiHitTimer_ = 0.0f;
        Hunter::Hitbox activeHitbox_ = Hunter::Hitbox::None;
        Hunter::Command buffered_ = Hunter::Command::None;
        float bufferTime_ = 0.0f;
        float rollDirection_ = 1.0f;
        float walkPhase_ = 0.0f;
        bool previousRightTrigger_ = false;
        Hunter::InputCombiner combiner_;
        Hunter::BladeKey blade_{ 0.0f, -35.0f, 0.0f, 0.0f };        // 今の刀の姿勢
        Hunter::BladeKey moveStartBlade_{ 0.0f, -35.0f, 0.0f, 0.0f };
        float bodyYaw_ = -20.0f;

        bool ready_ = false;
        struct Home { uint32_t id; Vector3 position; };
        std::vector<Home> homes_;           // 子の配置 (右向きのときの位置)
        Vector3 HomeOf(uint32_t id) const;
        UIFillBar gaugeBar_, enhancedBar_;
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
