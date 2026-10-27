#include "Assets/NativeComponents/MonkeyBoss2D.h"

#include <algorithm>
#include <cmath>

#include "EGGEngine/Component/JointComponent.h"

namespace EGGEngine {

    namespace {

        using Pose = MonkeyBoss2D::Pose;

        // ============================================================
        // 姿勢 (横から見た角度。度)
        //   body, head, thigh, shin, foot, armL, elbowL, handL, armR, elbowR, handR
        //   休み (kRest) は resources/scenes/MonkeyPose.scene.json のしゃがんだポーズと同じ
        // ============================================================
        constexpr Pose kRest        = {  -57.00f,    0.00f,   73.00f,  -68.00f,    0.00f,    2.73f,   20.00f,    0.00f,    2.73f,   20.00f,    0.00f };
        // 叩きつけ : 膝を少し伸ばして腕を頭上へ → 両手を前の床に叩きつける
        constexpr Pose kSlamUp      = {  -30.00f,   12.00f,   58.00f,  -50.00f,    0.00f,  165.00f,   25.00f,  190.00f,  165.00f,   25.00f,  190.00f };
        constexpr Pose kSlamHit     = {  -68.00f,   -5.00f,   75.00f,  -62.00f,    0.00f,   29.86f,    5.00f,    0.00f,   29.86f,    5.00f,    0.00f };
        // 飛びかかり : 深くしゃがむ → 膝を伸ばし切って跳ぶ → 空中で丸まる → 脚を下ろして落ちる → 着地
        constexpr Pose kJumpCrouch  = {  -66.00f,   -8.00f,   88.00f,  -82.00f,    0.00f, -110.00f,   15.00f,  -95.00f, -110.00f,   15.00f,  -95.00f };
        constexpr Pose kJumpTakeoff = {  -15.00f,   15.00f,    8.00f,    0.00f,   45.00f,  170.00f,   10.00f,  180.00f,  170.00f,   10.00f,  180.00f };
        constexpr Pose kJumpAir     = {  -35.00f,    5.00f,   70.00f,  -80.00f,   10.00f,  175.00f,   30.00f,  205.00f,  175.00f,   30.00f,  205.00f };
        constexpr Pose kJumpFall    = {  -50.00f,  -10.00f,   30.00f,  -20.00f,   20.00f,  185.00f,   15.00f,  200.00f,  185.00f,   15.00f,  200.00f };
        constexpr Pose kJumpLand    = {  -72.00f,   -5.00f,   88.00f,  -84.00f,    0.00f,   67.98f,    5.00f,    0.00f,   67.98f,    5.00f,    0.00f };
        // 突進の予備動作 : 牛のように頭を下げ、地面を手で 2 回ひっかく (右手 → 左手)。
        //   振り上げる (Up) → 前の地面に手を突く (Plant) → 後ろへ引っかく (Drag)
        constexpr Pose kPawReady    = {  -70.00f,  -14.00f,   82.00f,  -76.00f,    0.00f,   22.00f,   12.00f,    0.00f,   22.00f,   12.00f,    0.00f };
        constexpr Pose kPawRUp      = {  -63.00f,   -8.00f,   80.00f,  -74.00f,    0.00f,   24.00f,   12.00f,    0.00f,   60.00f,   55.00f,   60.00f };
        constexpr Pose kPawRPlant   = {  -70.00f,  -14.00f,   82.00f,  -76.00f,    0.00f,   24.00f,   12.00f,    0.00f,   30.00f,    4.00f,    0.00f };
        constexpr Pose kPawRDrag    = {  -74.00f,  -16.00f,   82.00f,  -76.00f,    0.00f,   24.00f,   12.00f,    0.00f,  -35.00f,    8.00f,  -20.00f };
        constexpr Pose kPawLUp      = {  -63.00f,   -8.00f,   80.00f,  -74.00f,    0.00f,   60.00f,   55.00f,   60.00f,   24.00f,   12.00f,    0.00f };
        constexpr Pose kPawLPlant   = {  -70.00f,  -14.00f,   82.00f,  -76.00f,    0.00f,   30.00f,    4.00f,    0.00f,   24.00f,   12.00f,    0.00f };
        constexpr Pose kPawLDrag    = {  -74.00f,  -16.00f,   82.00f,  -76.00f,    0.00f,  -35.00f,    8.00f,  -20.00f,   24.00f,   12.00f,    0.00f };
        // 突進 : 身をかがめて腕を後ろへ → 腕を前に交互に出して駆ける → 体を起こして滑って止まる
        constexpr Pose kDashWindup  = {  -72.00f,  -15.00f,   86.00f,  -80.00f,    0.00f, -110.00f,   15.00f,  -95.00f, -110.00f,   15.00f,  -95.00f };
        constexpr Pose kDashA       = {  -80.00f,   12.00f,   40.00f,  -75.00f,  -10.00f,   75.00f,   10.00f,   60.00f,   50.00f,   25.00f,   50.00f };
        constexpr Pose kDashB       = {  -80.00f,   12.00f,   55.00f,  -85.00f,  -10.00f,   50.00f,   25.00f,   50.00f,   75.00f,   10.00f,   60.00f };
        constexpr Pose kDashSkid    = {  -40.00f,    8.00f,   60.00f,  -50.00f,    0.00f,  -20.00f,   20.00f,    0.00f,  -20.00f,   20.00f,    0.00f };
        // ひっかき : 片腕を振り上げる → 前へ振り下ろす (右 → 左 → 右)
        constexpr Pose kScratchRUp  = {  -35.00f,    5.00f,   66.00f,  -58.00f,    0.00f,   10.00f,   20.00f,    0.00f,  150.00f,   70.00f,  230.00f };
        constexpr Pose kScratchRHit = {  -70.00f,   -8.00f,   70.00f,  -55.00f,    0.00f,  -10.00f,   30.00f,    0.00f,   20.00f,   10.00f,   40.00f };
        constexpr Pose kScratchLUp  = {  -35.00f,    5.00f,   66.00f,  -58.00f,    0.00f,  150.00f,   70.00f,  230.00f,   10.00f,   20.00f,    0.00f };
        constexpr Pose kScratchLHit = {  -70.00f,   -8.00f,   70.00f,  -55.00f,    0.00f,   20.00f,   10.00f,   40.00f,  -10.00f,   30.00f,    0.00f };
        // 倒されたとき : のけぞって腕を振り上げる → 胸を抱えて身もだえ (左右に揺れる) → 膝が崩れる → 前に突っ伏す
        constexpr Pose kDeathRecoil = {  -10.00f,   35.00f,   50.00f,  -40.00f,    0.00f,  150.00f,   40.00f,   60.00f,  140.00f,   50.00f,   60.00f };
        constexpr Pose kDeathClutchA = { -50.00f,  -20.00f,   72.00f,  -62.00f,    0.00f,   70.00f,  125.00f,   30.00f,   55.00f,  110.00f,   20.00f };
        constexpr Pose kDeathClutchB = { -38.00f,   22.00f,   66.00f,  -56.00f,    0.00f,   55.00f,  110.00f,   20.00f,   75.00f,  130.00f,   30.00f };
        constexpr Pose kDeathKneel  = {  -72.00f,  -15.00f,   88.00f,  -84.00f,    0.00f,   30.00f,   60.00f,    0.00f,   25.00f,   55.00f,    0.00f };
        constexpr Pose kDeathDown   = {  -92.00f,  -30.00f,   88.00f,  -84.00f,    0.00f,   95.00f,    8.00f,    0.00f,   88.00f,   12.00f,    0.00f };
        constexpr float kDeathTrembleStart = 0.18f, kDeathTrembleEnd = 1.30f;   // 苦しんで震える間
        // 歩き (ナックルウォーク) : A と B を交互に
        constexpr Pose kWalkA       = {  -55.00f,    3.00f,   70.00f,  -64.00f,    0.00f,   25.00f,   35.00f,    0.00f,  -15.00f,   15.00f,    0.00f };
        constexpr Pose kWalkB       = {  -55.00f,    3.00f,   70.00f,  -64.00f,    0.00f,  -15.00f,   15.00f,    0.00f,   25.00f,   35.00f,    0.00f };

        constexpr float kArmSplay = 4.0f;    // 腕を外へ開く角度
        constexpr float kLegSplay = 8.0f;    // 膝を外へ開く角度

        // 足の裏の中心 (MonkeyFoot.obj のローカル座標)
        const Vector3 kSoleLocal{ 0.0f, -0.3f, 0.0f };

        // ---- 攻撃のタイミング (秒。アニメーションの時間) ----
        constexpr float kSlamHitStart = 0.58f, kSlamHitEnd = 0.78f;
        constexpr float kJumpAim = 0.40f;                       // ここで着地点 (プレイヤーの位置) を決める
        constexpr float kJumpLiftoff = 0.50f, kJumpTouchdown = 1.45f;
        constexpr float kJumpBodyHitStart = 1.05f;              // 落ちてくる間は体に当たり判定
        constexpr float kShockwaveEnd = 1.62f;                  // 着地の衝撃波
        // 突進 : 地面を 2 回ひっかく (0.30〜1.05) → 身をかがめてためる → 突進。
        //   ひっかいている間 (kDashAim まで) はプレイヤーの方へ向き直す。ために入ったら向きは変えない
        constexpr float kPawStart = 0.30f, kPawInterval = 0.38f;  // ひっかき 1 回目の開始と、1 回の長さ
        constexpr float kDashAim = 1.05f;
        constexpr float kDashStart = 1.45f, kDashEnd = 2.00f, kSkidEnd = 2.30f;
        constexpr float kScratchInterval = 0.42f;               // ひっかき 1 回の長さ
        constexpr float kScratchUp = 0.18f, kScratchHit = 0.30f;    // 1 回の中の、振り上げ終わり・振り下ろし終わり
        constexpr float kScratchLungeTime = 0.14f;
        constexpr int kScratchCount = 3;

        float Smooth01(float t) {
            t = (std::clamp)(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // ひっかきの前進量 (0 〜 3 回分)。毎フレームの差分で動かす
        float ScratchAdvance(float t) {
            float sum = 0.0f;
            for (int i = 0; i < kScratchCount; ++i) {
                sum += Smooth01((t - (kScratchInterval * i + kScratchUp)) / kScratchLungeTime);
            }
            return sum;
        }

        void SetJoint(JointComponent* joint, const Vector3& degrees) {
            if (!joint) return;
            joint->SetAngle(degrees);
            joint->SnapToTarget();      // すぐ姿勢に反映 (足の位置を測るため)
        }

    } // namespace

    // ============================================================
    // 準備
    // ============================================================
    void MonkeyBoss2D::Start() {
        mode_ = Mode::Idle;
        modeTime_ = 0.0f;
        attackTime_ = 0.0f;
        time_ = 0.0f;
        const Vector3 here = owner.GetWorldPosition();
        baseY_ = here.y;
        lockedZ_ = here.z;
        pose_ = kRest;
        rigReady_ = false;
        groundChecked_ = false;
        hasGround_ = false;
        retreated_ = 0.0f;
        pressureTime_ = 0.0f;
        stuckTime_ = 0.0f;
        counterCount_ = 0;

        hitboxHomes_.clear();
        for (uint32_t id : { slamHitboxId_, scratchHitboxId_, bodyHitboxId_, shockwaveHitboxId_ }) {
            if (id == 0) continue;
            GameObject hitbox = owner.WithId(id);
            hitboxHomes_.push_back({ id, hitbox.GetPosition() });
            hitbox.SetActive(false);
        }
    }

    JointComponent* MonkeyBoss2D::FindJoint(const char* name) {
        const GameObject part = owner.FindInChildren(name);
        if (!part.IsValid() || !events) return nullptr;
        if (const auto* components = events->GetComponents(part.GetId())) {
            for (Component* c : *components) {
                if (auto* joint = dynamic_cast<JointComponent*>(c)) return joint;
            }
        }
        return nullptr;
    }

    bool MonkeyBoss2D::InitRig() {
        rig_ = owner.FindInChildren("MonkeyRig");
        root_ = owner.FindInChildren("Monkey");
        footL_ = owner.FindInChildren("L_Foot");
        footR_ = owner.FindInChildren("R_Foot");
        if (!rig_.IsValid() || !root_.IsValid() || !footL_.IsValid() || !footR_.IsValid()) return false;

        body_ = FindJoint("Body");
        head_ = FindJoint("Head");
        left_ = { FindJoint("L_UpperArm"), FindJoint("L_Forearm"), FindJoint("L_Hand"),
                  FindJoint("L_Thigh"), FindJoint("L_Shin"), FindJoint("L_Foot") };
        right_ = { FindJoint("R_UpperArm"), FindJoint("R_Forearm"), FindJoint("R_Hand"),
                   FindJoint("R_Thigh"), FindJoint("R_Shin"), FindJoint("R_Foot") };
        if (!body_ || !left_.thigh || !right_.thigh) return false;

        // 配置データの姿勢 (= 休みの姿勢) で足の裏がある場所を、地面の位置として覚える
        ApplyPose(kRest);
        restSole_ = SoleInRig();
        pose_ = kRest;

        yaw_ = rig_.GetRotation().y;
        facing_ = FacingToTarget();
        return true;
    }

    // ============================================================
    // BehaviorTreeAgent からの行動
    // ============================================================
    void MonkeyBoss2D::BeginDefeat() {
        if (mode_ == Mode::Defeated) return;
        // 倒された : 攻撃をやめて、その場で苦しんで倒れる (クリアのカメラが回っている間に動く)
        DisableAllHitboxes();
        startPose_ = pose_;
        attackTime_ = 0.0f;
        modeTime_ = 0.0f;
        mode_ = Mode::Defeated;
        Vector3 here = owner.GetWorldPosition();
        here.y = baseY_;
        owner.SetWorldPosition(here);
    }

    void MonkeyBoss2D::OnEvent(const std::string& event, GameObject sender) {
        if (event == "Monster.Defeated" && sender.GetId() == owner.GetId()) {
            BeginDefeat();
            return;
        }
        // クリア (QuestEndDirector が Monster.Defeated を受けて出す)。Monster.Defeated より先に届くこともあるので、ここでも倒れ始める
        //   → 続けて届く Quest.End で止まらない (倒れるアニメーションを続ける)
        if (event == "Quest.Clear") {
            BeginDefeat();
            return;
        }
        if (event == "Quest.End") {
            if (mode_ != Mode::Defeated) {
                cinematicHold_ = true;
                DisableAllHitboxes();
            }
            return;
        }
        if (cinematicHold_) return;
        if (mode_ == Mode::Defeated) return;
        if (event.rfind("AI.", 0) != 0) return;
        if (IsAttacking() || modeTime_ > 0.0f) return;      // 行動中は次の指示を受けない
        const std::string action = event.substr(3);
        const float distance = std::fabs(TargetX() - owner.GetWorldPosition().x);

        auto observe = [this](Mode mode, float duration) { mode_ = mode; modeTime_ = duration; };
        if (action == "FarObserve") {
            observe(Mode::FarObserve, 1.45f);
        } else if (action == "CloseObserve") {
            observe(Mode::CloseObserve, 1.45f);
        } else if (action == "ApproachMelee") {
            observe(Mode::ApproachMelee, 1.25f);
        } else if (action == "Slam" || action == "Melee") {
            if (distance > slamRange_) observe(Mode::CloseObserve, 1.2f); else BeginAttack(Mode::Slam);
        } else if (action == "Scratch") {
            if (distance > scratchRange_) observe(Mode::CloseObserve, 1.2f); else BeginAttack(Mode::Scratch);
        } else if (action == "Dash" || action == "Charge") {
            if (distance > dashRange_) observe(Mode::CloseObserve, 1.2f); else BeginAttack(Mode::Dash);
        } else if (action == "Jump" || action == "JumpAttack" || action == "Shoot") {
            if (distance > jumpRange_) observe(Mode::CloseObserve, 1.2f); else BeginAttack(Mode::Jump);
        }
    }

    void MonkeyBoss2D::BeginAttack(Mode mode) {
        mode_ = mode;
        modeTime_ = 0.0f;
        attackTime_ = 0.0f;
        startPose_ = pose_;
        facing_ = FacingToTarget();     // 攻撃中は向きを変えない
        jumpFromX_ = jumpToX_ = owner.GetWorldPosition().x;
        // 攻撃したら、また下がってよい
        retreated_ = 0.0f;
        pressureTime_ = 0.0f;
        stuckTime_ = 0.0f;
        DisableAllHitboxes();
        // 行動の始まりを知らせる (サウンドの PlaySound の when = Event で、event に "Monkey.Slam" などと書くと鳴らせる)
        switch (mode) {
        case Mode::Slam:    Raise("Monkey.Slam"); break;
        case Mode::Scratch: Raise("Monkey.Scratch"); break;
        case Mode::Dash:    Raise("Monkey.Dash"); break;
        case Mode::Jump:    Raise("Monkey.Jump"); break;
        default: break;
        }
    }

    void MonkeyBoss2D::EndAttack() {
        DisableAllHitboxes();
        mode_ = Mode::Idle;
        pose_ = kRest;
        Vector3 here = owner.GetWorldPosition();
        here.y = baseY_;
        here.z = lockedZ_;
        owner.SetWorldPosition(here);
    }

    // ============================================================
    // 毎フレーム
    // ============================================================
    void MonkeyBoss2D::Update(float dt) {
        if (cinematicHold_) return;
        time_ += dt;
        if (!rigReady_) rigReady_ = InitRig();
        if (!groundChecked_) {
            // 最初の 1 回 : 足場の上に立たせる
            groundChecked_ = true;
            Vector3 here = owner.GetWorldPosition();
            float groundY = 0.0f;
            if (FindGroundY(here.x, groundY)) {
                hasGround_ = true;
                baseY_ = groundY;
                here.y = baseY_;
                owner.SetWorldPosition(here);
            }
        }

        if (mode_ == Mode::Defeated) {
            attackTime_ += dt;
            pose_ = Sample(Track(Mode::Defeated), attackTime_, startPose_);
            // 苦しんで震える (始めと終わりはなめらかに強さを変える)
            if (attackTime_ > kDeathTrembleStart && attackTime_ < kDeathTrembleEnd) {
                const float u = (attackTime_ - kDeathTrembleStart) / (kDeathTrembleEnd - kDeathTrembleStart);
                const float strength = std::sin(3.14159265f * u);
                const float shake = std::sin(time_ * 31.0f) * strength;
                const float shake2 = std::sin(time_ * 23.0f + 1.3f) * strength;
                pose_.body += 3.0f * shake;
                pose_.head += 7.0f * shake2;
                pose_.armL += 6.0f * shake;
                pose_.armR -= 6.0f * shake2;
                pose_.elbowL += 5.0f * shake2;
                pose_.elbowR += 5.0f * shake;
            }
        } else if (IsAttacking()) {
            UpdateAttack(dt);
        } else {
            UpdateMove(dt);
        }

        if (rigReady_) {
            ApplyPose(pose_);
            PlantFeet();
            UpdateFacing(dt);
        }
    }

    void MonkeyBoss2D::UpdateMove(float dt) {
        float moved = 0.0f;
        const float here = owner.GetWorldPosition().x;
        const float target = TargetX();
        const float dx = target - here;
        const float distance = std::fabs(dx);
        const float toward = dx < 0.0f ? -1.0f : 1.0f;

        if (mode_ == Mode::CloseObserve || mode_ == Mode::ApproachMelee) {
            const float stop = mode_ == Mode::CloseObserve ? closeRange_ : meleeApproachRange_;
            if (distance > stop) moved = toward * (std::min)(closeSpeed_ * dt, distance - stop);
        } else if (mode_ == Mode::FarObserve && distance > 1.0e-4f) {
            if (distance < farMinDistance_) {
                // 距離を取る。ただし下がれる合計 (retreatLimit) まで
                if (retreated_ < retreatLimit_) moved = -toward * (std::min)(farSpeed_ * dt, retreatLimit_ - retreated_);
            } else if (distance > farMaxDistance_) {
                moved = toward * farSpeed_ * dt;
            }
        }
        if (moved != 0.0f) {
            const float wanted = moved;
            MoveX(moved);
            moved = owner.GetWorldPosition().x - here;      // 端・足場の切れ目で止まったら、実際に動いた分だけ
            if (wanted * toward < 0.0f) {
                retreated_ += std::fabs(moved);
                stuckTime_ = std::fabs(moved) < std::fabs(wanted) * 0.25f ? stuckTime_ + dt : 0.0f;
            }
        }

        // 下がっている最中 : 詰められた・下がりきった・追い詰められたら、反撃に出る (いつまでも逃げ続けない)
        if (mode_ == Mode::FarObserve && distance < farMinDistance_) {
            pressureTime_ = distance <= pressureRange_ ? pressureTime_ + dt : 0.0f;
            const bool pressed = pressureTime_ >= pressureDelay_;
            const bool exhausted = retreated_ >= retreatLimit_ - 1.0e-3f;
            const bool cornered = stuckTime_ >= 0.25f;
            if (pressed || exhausted || cornered) {
                CounterAttack(distance);
                return;
            }
        } else {
            pressureTime_ = 0.0f;
            stuckTime_ = 0.0f;
        }

        if (modeTime_ > 0.0f) {
            modeTime_ = (std::max)(0.0f, modeTime_ - dt);
            if (modeTime_ <= 0.0f) mode_ = Mode::Idle;
        }
        if (distance > 0.3f) facing_ = toward;      // 下がるときもプレイヤーの方を向いたまま
        UpdateIdlePose(dt, std::fabs(moved));
    }

    void MonkeyBoss2D::CounterAttack(float distance) {
        modeTime_ = 0.0f;
        if (distance <= slamRange_) {
            BeginAttack((counterCount_++ % 2 == 0) ? Mode::Scratch : Mode::Slam);
        } else if (distance <= scratchRange_) {
            BeginAttack(Mode::Scratch);     // ひっかくたびに前進するので、少し離れていても届く
        } else if (distance <= 8.0f) {
            BeginAttack(Mode::Dash);
        } else if (distance <= jumpRange_) {
            BeginAttack(Mode::Jump);
        } else {
            mode_ = Mode::CloseObserve;     // 遠すぎる : 近づく
            modeTime_ = 1.2f;
        }
    }

    void MonkeyBoss2D::UpdateIdlePose(float dt, float moved) {
        Pose target;
        if (moved > 1.0e-5f) {
            // 歩き : 進んだ距離に合わせて腕を交互に出す
            walkPhase_ += moved * 2.2f;
            target = Lerp(kWalkA, kWalkB, 0.5f + 0.5f * std::sin(walkPhase_));
        } else {
            // 待機 : ゆっくり呼吸する
            target = kRest;
            const float breath = std::sin(time_ * 1.8f);
            target.body += 2.0f * breath;
            target.head -= 2.0f * breath;
        }
        pose_ = Lerp(pose_, target, 1.0f - std::exp(-10.0f * dt));
    }

    void MonkeyBoss2D::UpdateAttack(float dt) {
        const float previous = attackTime_;
        attackTime_ += dt * animationSpeed_;
        const float t = attackTime_;
        const std::vector<Key>& track = Track(mode_);
        pose_ = Sample(track, t, startPose_);
        // この時刻をちょうど越えたフレームか (行動の途中のタイミングを知らせるイベント用)
        auto crossed = [previous, t](float time) { return previous < time && t >= time; };

        switch (mode_) {
        case Mode::Slam:
            SetHitbox(slamHitboxId_, t >= kSlamHitStart && t < kSlamHitEnd);
            if (crossed(kSlamHitStart)) Raise("Monkey.SlamHit");          // 腕を地面に叩きつけた
            break;

        case Mode::Scratch: {
            bool hit = false;
            int struck = 0;
            for (int i = 0; i < kScratchCount; ++i) {
                const float start = kScratchInterval * i;
                hit = hit || (t >= start + kScratchUp + 0.02f && t < start + kScratchHit + 0.04f);
                if (crossed(start + kScratchUp + 0.02f)) struck = i + 1;
            }
            SetHitbox(scratchHitboxId_, hit);   // 1 回ごとに切れるので、毎回新しく当たる
            // 攻撃判定を向きに合わせて置いてから知らせる (エフェクトが判定の位置に出せるように)
            if (struck > 0) Raise("Monkey.ScratchHit:" + std::to_string(struck));
            MoveX(facing_ * scratchLunge_ * (ScratchAdvance(t) - ScratchAdvance(previous)));
            break;
        }

        case Mode::Dash: {
            if (t < kDashAim) facing_ = FacingToTarget();   // ひっかいている間は、プレイヤーの方を向き続ける
            float speed = 0.0f;
            if (t >= kDashStart && t < kDashEnd) speed = dashSpeed_;
            else if (t >= kDashEnd && t < kSkidEnd) speed = dashSpeed_ * 0.6f * (1.0f - (t - kDashEnd) / (kSkidEnd - kDashEnd));
            MoveX(facing_ * speed * (t - previous));
            SetHitbox(bodyHitboxId_, t >= kDashStart && t < kDashEnd + 0.05f);
            if (crossed(kDashStart)) Raise("Monkey.DashStart");            // 走り出した
            if (crossed(kDashEnd)) Raise("Monkey.DashSkid");               // 止まろうとして滑る
            break;
        }

        case Mode::Jump: {
            Vector3 here = owner.GetWorldPosition();
            if (t < kJumpAim) {
                facing_ = FacingToTarget();
            } else if (previous < kJumpAim) {
                // 跳ぶ直前に、着地点 (今のプレイヤーの位置) を決める。
                // 足場の外なら、足場がある所まで手前に戻す
                jumpFromX_ = here.x;
                jumpFromY_ = baseY_;
                jumpToX_ = (std::clamp)(TargetX(), arenaMinX_, arenaMaxX_);
                jumpToY_ = baseY_;
                if (hasGround_) {
                    float groundY = 0.0f;
                    const float back = jumpToX_ < jumpFromX_ ? 0.5f : -0.5f;
                    bool found = false;
                    for (int i = 0; i < 80 && !found; ++i) {
                        found = FindGroundY(jumpToX_, groundY);
                        if (!found) {
                            if (std::fabs(jumpToX_ - jumpFromX_) <= 0.5f) { jumpToX_ = jumpFromX_; break; }
                            jumpToX_ += back;
                        }
                    }
                    jumpToY_ = found ? groundY : baseY_;
                }
                if (std::fabs(jumpToX_ - jumpFromX_) > 0.1f) facing_ = jumpToX_ < jumpFromX_ ? -1.0f : 1.0f;
            }
            if (t >= kJumpLiftoff && t < kJumpTouchdown) {
                const float u = (t - kJumpLiftoff) / (kJumpTouchdown - kJumpLiftoff);
                here.x = jumpFromX_ + (jumpToX_ - jumpFromX_) * u;
                here.y = jumpFromY_ + (jumpToY_ - jumpFromY_) * u + 4.0f * jumpHeight_ * u * (1.0f - u);
            } else if (t >= kJumpTouchdown) {
                here.x = jumpToX_;
                baseY_ = jumpToY_;
                here.y = baseY_;
            }
            here.z = lockedZ_;
            owner.SetWorldPosition(here);
            SetHitbox(bodyHitboxId_, t >= kJumpBodyHitStart && t < kJumpTouchdown);
            SetHitbox(shockwaveHitboxId_, t >= kJumpTouchdown && t < kShockwaveEnd);
            if (crossed(kJumpLiftoff)) Raise("Monkey.JumpTakeoff");        // 跳んだ
            if (crossed(kJumpTouchdown)) Raise("Monkey.JumpLand");         // 着地した (衝撃波)
            break;
        }

        default:
            break;
        }

        if (t >= track.back().time) EndAttack();
    }

    // ============================================================
    // アニメーション
    // ============================================================
    MonkeyBoss2D::Pose MonkeyBoss2D::Lerp(const Pose& a, const Pose& b, float t) {
        auto l = [t](float x, float y) { return x + (y - x) * t; };
        return Pose{ l(a.body, b.body), l(a.head, b.head), l(a.thigh, b.thigh), l(a.shin, b.shin), l(a.foot, b.foot),
                     l(a.armL, b.armL), l(a.elbowL, b.elbowL), l(a.handL, b.handL),
                     l(a.armR, b.armR), l(a.elbowR, b.elbowR), l(a.handR, b.handR) };
    }

    MonkeyBoss2D::Pose MonkeyBoss2D::Sample(const std::vector<Key>& keys, float time, const Pose& start) {
        auto poseOf = [&start](const Key& key) -> const Pose& { return key.pose ? *key.pose : start; };
        if (keys.empty()) return start;
        if (time <= keys.front().time) return poseOf(keys.front());
        for (size_t i = 0; i + 1 < keys.size(); ++i) {
            const Key& a = keys[i];
            const Key& b = keys[i + 1];
            if (time > b.time) continue;
            const float span = b.time - a.time;
            float u = span > 1.0e-5f ? (time - a.time) / span : 1.0f;
            u = b.ease == Ease::In ? u * u : Smooth01(u);     // In : 最後に向かって加速 (叩きつけ・着地)
            return Lerp(poseOf(a), poseOf(b), u);
        }
        return poseOf(keys.back());
    }

    const std::vector<MonkeyBoss2D::Key>& MonkeyBoss2D::Track(Mode mode) {
        constexpr Ease S = Ease::Smooth;
        constexpr Ease I = Ease::In;
        // 倒されたとき (全部で約 1.6 秒。クリアのカメラが回る 2 秒の間に倒れきる)
        static const std::vector<Key> death = {
            { 0.00f, nullptr, S }, { 0.18f, &kDeathRecoil, S }, { 0.50f, &kDeathClutchA, S }, { 0.78f, &kDeathClutchB, S },
            { 1.02f, &kDeathClutchA, S }, { 1.30f, &kDeathKneel, S }, { 1.62f, &kDeathDown, I },
        };
        if (mode == Mode::Defeated) return death;
        static const std::vector<Key> slam = {
            { 0.00f, nullptr, S }, { 0.45f, &kSlamUp, S }, { 0.52f, &kSlamUp, S },
            { 0.64f, &kSlamHit, I }, { 0.95f, &kSlamHit, S }, { 1.35f, &kRest, S } };
        static const std::vector<Key> jump = {
            { 0.00f, nullptr, S }, { kJumpAim, &kJumpCrouch, S }, { 0.55f, &kJumpTakeoff, S },
            { 0.85f, &kJumpAir, S }, { 1.25f, &kJumpFall, S }, { kJumpTouchdown, &kJumpLand, I },
            { 1.85f, &kJumpLand, S }, { 2.30f, &kRest, S } };
        static const std::vector<Key> dash = [] {
            std::vector<Key> k = { { 0.00f, nullptr, S }, { kPawStart, &kPawReady, S } };
            // 地面を 2 回ひっかく (右手 → 左手)
            const Pose* up[2] = { &kPawRUp, &kPawLUp };
            const Pose* plant[2] = { &kPawRPlant, &kPawLPlant };
            const Pose* drag[2] = { &kPawRDrag, &kPawLDrag };
            for (int i = 0; i < 2; ++i) {
                const float start = kPawStart + kPawInterval * i;
                k.push_back({ start + 0.14f, up[i], S });       // 振り上げる
                k.push_back({ start + 0.20f, plant[i], I });    // 前の地面に突く
                k.push_back({ start + 0.34f, drag[i], S });     // 後ろへ引っかく
            }
            // 身をかがめて腕を後ろへ引き、ためる
            k.push_back({ kDashAim + 0.25f, &kDashWindup, S });
            k.push_back({ kDashStart, &kDashWindup, S });
            int step = 0;
            for (float t = kDashStart + 0.08f; t < kDashEnd; t += 0.11f, ++step) k.push_back({ t, step % 2 == 0 ? &kDashA : &kDashB, S });
            k.push_back({ kDashEnd, k.back().pose, S });
            k.push_back({ kSkidEnd, &kDashSkid, S });
            k.push_back({ kSkidEnd + 0.35f, &kRest, S });
            return k;
        }();
        static const std::vector<Key> scratch = [] {
            std::vector<Key> k = { { 0.00f, nullptr, S } };
            const Pose* up[kScratchCount] = { &kScratchRUp, &kScratchLUp, &kScratchRUp };
            const Pose* hit[kScratchCount] = { &kScratchRHit, &kScratchLHit, &kScratchRHit };
            for (int i = 0; i < kScratchCount; ++i) {
                k.push_back({ kScratchInterval * i + kScratchUp, up[i], S });
                k.push_back({ kScratchInterval * i + kScratchHit, hit[i], I });
            }
            k.push_back({ 1.40f, &kScratchRHit, S });
            k.push_back({ 1.80f, &kRest, S });
            return k;
        }();
        static const std::vector<Key> none = { { 0.0f, &kRest, S } };
        switch (mode) {
        case Mode::Slam: return slam;
        case Mode::Jump: return jump;
        case Mode::Dash: return dash;
        case Mode::Scratch: return scratch;
        default: return none;
        }
    }

    // 横から見た角度 (体全体での向き) を、各関節の「親からの角度」に直して渡す
    void MonkeyBoss2D::ApplyPose(const Pose& p) {
        SetJoint(body_, { p.body, 0.0f, 0.0f });
        SetJoint(head_, { p.head - p.body, 0.0f, 0.0f });
        auto limb = [&](const Limb& l, float side, float arm, float elbow, float hand) {
            SetJoint(l.upper, { arm - p.body, 0.0f, -side * kArmSplay });
            SetJoint(l.fore, { elbow, 0.0f, 0.0f });
            SetJoint(l.hand, { hand - (arm + elbow), 0.0f, side * kArmSplay });
            SetJoint(l.thigh, { p.thigh - p.body, 0.0f, -side * kLegSplay });
            SetJoint(l.shin, { p.shin - p.thigh, 0.0f, 0.0f });
            SetJoint(l.foot, { p.foot - p.shin, 0.0f, side * kLegSplay });
        };
        limb(left_, -1.0f, p.armL, p.elbowL, p.handL);
        limb(right_, 1.0f, p.armR, p.elbowR, p.handR);
    }

    Vector3 MonkeyBoss2D::SoleInRig() const {
        const Vector3 left = Matrix4x4::Transform(kSoleLocal, footL_.GetWorldMatrix());
        const Vector3 right = Matrix4x4::Transform(kSoleLocal, footR_.GetWorldMatrix());
        const Vector3 middle = (left + right) * 0.5f;
        return Matrix4x4::Transform(middle, Matrix4x4::Inverse(rig_.GetWorldMatrix()));
    }

    // 足の裏が休みの位置 (地面) に来るように、腰 (Monkey) を上下・前後に動かす。
    // 膝を伸ばせば体が持ち上がり、曲げれば沈む
    void MonkeyBoss2D::PlantFeet() {
        const Vector3 sole = SoleInRig();
        Vector3 position = root_.GetPosition();
        position.y += restSole_.y - sole.y;
        position.z += restSole_.z - sole.z;
        root_.SetPosition(position);
    }

    void MonkeyBoss2D::UpdateFacing(float dt) {
        // モデルの正面は -Z。Y を +90° 回すと -X (左)、-90° で +X (右) を向く
        const float targetYaw = -90.0f * facing_;
        yaw_ += (targetYaw - yaw_) * (1.0f - std::exp(-14.0f * dt));
        Vector3 rotation = rig_.GetRotation();
        rotation.y = yaw_;
        rig_.SetRotation(rotation);
    }

    // ============================================================
    // 攻撃判定
    // ============================================================
    void MonkeyBoss2D::SetHitbox(uint32_t id, bool active) {
        if (id == 0) return;
        GameObject hitbox = owner.WithId(id);
        if (active) {
            // 配置データの x を「正面方向の距離」として、向いている側に置く
            for (const HitboxHome& home : hitboxHomes_) {
                if (home.id != id) continue;
                Vector3 position = home.position;
                position.x = facing_ * std::fabs(home.position.x);
                hitbox.SetPosition(position);
            }
        }
        if (hitbox.IsActive() != active) hitbox.SetActive(active);
    }

    void MonkeyBoss2D::DisableAllHitboxes() {
        for (const HitboxHome& home : hitboxHomes_) owner.WithId(home.id).SetActive(false);
    }

    // ============================================================
    // 移動
    // ============================================================
    float MonkeyBoss2D::TargetX() const {
        const GameObject target = owner.WithId(targetId_);
        return target.IsValid() ? target.GetWorldPosition().x : owner.GetWorldPosition().x;
    }

    float MonkeyBoss2D::FacingToTarget() const {
        const float dx = TargetX() - owner.GetWorldPosition().x;
        if (std::fabs(dx) < 0.05f) return facing_;
        return dx < 0.0f ? -1.0f : 1.0f;
    }

    void MonkeyBoss2D::MoveX(float dx) {
        if (dx == 0.0f) return;
        Vector3 here = owner.GetWorldPosition();
        const float x = (std::clamp)(here.x + dx, arenaMinX_, arenaMaxX_);
        if (hasGround_) {
            // 足場の外へは出ない。足場の上なら、その高さに合わせる (少しの段差・傾きに沿う)
            float groundY = 0.0f;
            if (!FindGroundY(x, groundY)) return;
            baseY_ = groundY;
            here.y = baseY_;
        }
        here.x = x;
        here.z = lockedZ_;
        owner.SetWorldPosition(here);
    }

    bool MonkeyBoss2D::FindGroundY(float x, float& outY) {
        if (!events) return false;
        // 今の足の高さより少し上から、真下へ。自分 (と子) のコライダーには当てない
        const float footY = (std::min)(owner.GetWorldPosition().y, baseY_) - groundOffset_;
        constexpr float kStepUp = 1.5f;      // これより高い段差には上らない
        const Vector3 origin{ x, footY + kStepUp, lockedZ_ };
        Vector3 hit, normal;
        if (!events->Raycast(origin, Vector3{ 0.0f, -1.0f, 0.0f }, 60.0f, owner.GetId(), hit, normal)) return false;
        if (normal.y < 0.5f) return false;   // 壁の側面などは足場にしない
        outY = hit.y + groundOffset_;
        return true;
    }

    void MonkeyBoss2D::Reflect(PropertyVisitor& v) {
        v.ObjectRef("target", targetId_);
        v.ObjectRef("slamHitbox", slamHitboxId_);
        v.ObjectRef("scratchHitbox", scratchHitboxId_);
        v.ObjectRef("bodyHitbox", bodyHitboxId_);
        v.ObjectRef("shockwaveHitbox", shockwaveHitboxId_);
        v.Float("closeRange", closeRange_, 0.1f);
        v.Float("meleeApproachRange", meleeApproachRange_, 0.1f);
        v.Float("slamRange", slamRange_, 0.1f);
        v.Float("scratchRange", scratchRange_, 0.1f);
        v.Float("dashRange", dashRange_, 0.1f);
        v.Float("jumpRange", jumpRange_, 0.1f);
        v.Float("closeSpeed", closeSpeed_, 0.1f);
        v.Float("farSpeed", farSpeed_, 0.1f);
        v.Float("farMinDistance", farMinDistance_, 0.1f);
        v.Float("farMaxDistance", farMaxDistance_, 0.1f);
        v.Float("dashSpeed", dashSpeed_, 0.1f);
        v.Float("jumpHeight", jumpHeight_, 0.1f);
        v.Float("groundOffset", groundOffset_, 0.05f);
        v.Float("scratchLunge", scratchLunge_, 0.05f);
        v.Float("arenaMinX", arenaMinX_, 0.1f);
        v.Float("arenaMaxX", arenaMaxX_, 0.1f);
        v.Float("animationSpeed", animationSpeed_, 0.05f);
        v.Float("retreatLimit", retreatLimit_, 0.1f);
        v.Float("pressureRange", pressureRange_, 0.1f);
        v.Float("pressureDelay", pressureDelay_, 0.01f);
    }

} // namespace EGGEngine
