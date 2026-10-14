#include "Assets/NativeComponents/HunterPlayerController.h"

#include <algorithm>
#include <cmath>

#include "EGGEngine/TileMap/TileMap.h"

namespace EGGEngine {

    using Hunter::Command;
    using Hunter::Hitbox;
    using Hunter::Move;
    using Hunter::MoveData;

    namespace {
        constexpr float kIdleBladeAngle = -35.0f;       // 構え : 刀を肩に担ぐ
        constexpr float kRollInvincibleStart = 0.04f;   // ローリングの無敵時間 (秒)
        constexpr float kRollInvincibleEnd = 0.36f;
        constexpr float kRollCancel = 0.40f;            // ローリングの後半から次の行動へ
        constexpr float kBladeBlendTime = 0.06f;        // 技の出だしで、前の刀の姿勢から滑らかにつなぐ時間
        constexpr float kHelmBranchDelay = 0.06f;       // 突進突きが当たってから飛び上がるまで
        const Vector4 kGaugeColor{ 0.55f, 0.80f, 1.00f, 1.0f };
        const Vector4 kGaugeReadyColor{ 1.00f, 0.82f, 0.20f, 1.0f };    // 2/3 以上 (強化できる)
    }

    float HunterPlayerController::Smooth01(float t) {
        t = (std::clamp)(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // ============================================================
    // 準備
    // ============================================================
    void HunterPlayerController::Start() {
        state_ = State::Ground;
        move_ = Move::None;
        moveTime_ = 0.0f;
        time_ = 0.0f;
        verticalVelocity_ = 0.0f;
        grounded_ = false;
        gauge_ = (std::clamp)(startGauge_, 0.0f, 1.0f);
        enhanced_ = false;
        enhancedTime_ = 0.0f;
        hitStop_ = 0.0f;
        buffered_ = Command::None;
        combiner_.Clear();
        combiner_.window = simultaneousWindow_;
        blade_ = { 0.0f, kIdleBladeAngle, 0.0f, 0.0f };
        ready_ = false;
    }

    bool HunterPlayerController::Init() {
        homes_.clear();
        for (uint32_t id : { bodyId_, swordPivotId_, hitFrontId_, hitThrustId_, hitWideId_, hitHelmId_ }) {
            if (id != 0) homes_.push_back({ id, owner.WithId(id).GetPosition() });
        }
        for (uint32_t id : { hitFrontId_, hitThrustId_, hitWideId_, hitHelmId_ }) {
            if (id != 0) owner.WithId(id).SetActive(false);
        }
        gaugeBar_.Init(events, owner.WithId(gaugeFillId_));
        enhancedBar_.Init(events, owner.WithId(enhancedTimeFillId_));
        return true;
    }

    Vector3 HunterPlayerController::HomeOf(uint32_t id) const {
        for (const Home& h : homes_) if (h.id == id) return h.position;
        return Vector3{ 0.0f, 0.0f, 0.0f };
    }

    // ============================================================
    // 毎フレーム
    // ============================================================
    void HunterPlayerController::Update(float dt) {
        dt = (std::clamp)(dt, 0.0f, 0.05f);
        if (dt <= 0.0f || !owner.IsValid()) return;
        if (!ready_) ready_ = Init();
        time_ += dt;

        float moveX = 0.0f;
        bool rollPressed = false, rollHeld = false;
        ReadInput(moveX, rollPressed, rollHeld);

        // 強化状態の時間切れ
        if (enhanced_) {
            enhancedTime_ -= dt;
            if (enhancedTime_ <= 0.0f) { enhanced_ = false; enhancedTime_ = 0.0f; }
        }

        // 当たった瞬間の手応え (ヒットストップ) : 少しの間、技の時間を止める
        const bool frozen = hitStop_ > 0.0f;
        if (frozen) {
            hitStop_ = (std::max)(0.0f, hitStop_ - dt);
        } else {
            TryConsumeBuffer(moveX);
            switch (state_) {
            case State::Attack: UpdateAttack(dt); break;
            case State::Roll:   UpdateRoll(dt); break;
            default:            UpdateGround(dt, moveX, rollPressed, rollHeld); break;
            }
            UpdateGravity(dt);
        }

        UpdateHitbox(frozen ? 0.0f : dt);
        UpdateHurtboxes();
        UpdateVisuals(dt, moveX);
        UpdateUI();
    }

    void HunterPlayerController::ReadInput(float& moveX, bool& rollPressed, bool& rollHeld) {
        Input* input = Input::GetInstance();
        const bool pad = useGamePad_ && input->IsGamePadConnected();
        if (input->IsKeyDown(leftKey_)) moveX -= 1.0f;
        if (input->IsKeyDown(rightKey_)) moveX += 1.0f;
        if (pad && std::fabs(input->GetLeftStickX()) > 0.25f) moveX += input->GetLeftStickX();
        moveX = (std::clamp)(moveX, -1.0f, 1.0f);

        rollPressed = input->IsKeyTriggered(rollKey_) || (pad && input->IsGamePadButtonTriggered(Input::GamePadButton::A));
        rollHeld = input->IsKeyDown(rollKey_) || (pad && input->IsGamePadButtonDown(Input::GamePadButton::A));

        uint8_t pressed = 0;
        if (input->IsKeyTriggered(attack1Key_) || (pad && input->IsGamePadButtonTriggered(Input::GamePadButton::Y))) pressed |= Hunter::InputCombiner::kAttack1;
        if (input->IsKeyTriggered(attack2Key_) || (pad && input->IsGamePadButtonTriggered(Input::GamePadButton::B))) pressed |= Hunter::InputCombiner::kAttack2;
        const bool rightTrigger = pad && input->GetRightTrigger() > 0.5f;
        if (input->IsKeyTriggered(attack3Key_) || (rightTrigger && !previousRightTrigger_)) pressed |= Hunter::InputCombiner::kAttack3;
        previousRightTrigger_ = rightTrigger;

        combiner_.window = simultaneousWindow_;
        combiner_.Press(pressed, time_);
        const Command command = combiner_.Poll(time_, enhanced_);
        if (command != Command::None) { buffered_ = command; bufferTime_ = time_; }

        // 方向を入れてスペース = ローリング (止まっていたら、しゃがみ。UpdateGround で扱う)
        if (rollPressed && std::fabs(moveX) > 0.2f) {
            buffered_ = Command::Roll;
            bufferTime_ = time_;
            rollDirection_ = moveX < 0.0f ? -1.0f : 1.0f;
        }
        if (buffered_ != Command::None && time_ - bufferTime_ > inputBuffer_) buffered_ = Command::None;
    }

    bool HunterPlayerController::CanAct() const {
        switch (state_) {
        case State::Ground:
        case State::Crouch: return true;
        case State::Roll:   return moveTime_ >= kRollCancel;
        case State::Attack: return moveTime_ >= Hunter::GetMove(move_).cancelTime;
        }
        return false;
    }

    void HunterPlayerController::TryConsumeBuffer(float moveX) {
        if (buffered_ == Command::None || !CanAct()) return;
        const Command command = buffered_;
        buffered_ = Command::None;
        if (command == Command::Roll) {
            StartRoll(rollDirection_);
            return;
        }
        const Move current = state_ == State::Attack ? move_ : Move::None;
        const Move next = Hunter::NextMove(current, command, gauge_, enhanced_);
        if (next != Move::None) StartMove(next, moveX, true);
    }

    void HunterPlayerController::StartMove(Move move, float moveX, bool allowTurn) {
        SetHitbox(activeHitbox_, false);
        if (allowTurn && std::fabs(moveX) > 0.2f) facing_ = moveX < 0.0f ? -1.0f : 1.0f;   // 技の出だしで向きを変えられる
        state_ = State::Attack;
        move_ = move;
        moveTime_ = 0.0f;
        moveStartBlade_ = blade_;
        hitConfirmed_ = false;
        multiHitTimer_ = 0.0f;
        enteredEnhancedThisMove_ = false;

        if (move == Move::SpiritBig) {
            // 2/3 を使う。満タンだった分は残す
            gauge_ = (std::max)(0.0f, gauge_ - Hunter::kSpiritCost);
        } else if (move == Move::HelmLeap) {
            verticalVelocity_ = helmLeapSpeed_;
            grounded_ = false;
        }
        Raise(std::string("Hunter.") + Hunter::GetMove(move).name);
    }

    void HunterPlayerController::StartRoll(float direction) {
        SetHitbox(activeHitbox_, false);
        state_ = State::Roll;
        move_ = Move::None;
        moveTime_ = 0.0f;
        facing_ = direction;
        Raise("Hunter.Roll");
    }

    void HunterPlayerController::EndAction() {
        SetHitbox(activeHitbox_, false);
        state_ = State::Ground;
        move_ = Move::None;
        moveTime_ = 0.0f;
    }

    // ============================================================
    // 攻撃
    // ============================================================
    void HunterPlayerController::UpdateAttack(float dt) {
        const MoveData& data = Hunter::GetMove(move_);
        const float previous = moveTime_;
        moveTime_ += dt;
        const float t = moveTime_;

        // 技ごとの踏み込み / 下がり
        if (data.stepDistance != 0.0f && data.stepEnd > data.stepStart) {
            auto progress = [&](float time) { return Smooth01((time - data.stepStart) / (data.stepEnd - data.stepStart)); };
            MoveX(facing_ * data.stepDistance * (progress(t) - progress(previous)));
        }

        // 大きな横なぎ : 振り抜いたところで強化状態に入る
        if (move_ == Move::SpiritBig && !enteredEnhancedThisMove_ && t >= data.hitStart) {
            enteredEnhancedThisMove_ = true;
            enhanced_ = true;
            enhancedTime_ = enhancedDuration_;
            Raise("Hunter.Enhanced");
        }

        switch (move_) {
        case Move::ThrustDash:
            // 突進突きが当たったら、飛び上がって兜割りへ
            if (hitConfirmed_ && t >= hitConfirmTime_ + kHelmBranchDelay) {
                StartMove(Move::HelmLeap, 0.0f, false);
                return;
            }
            break;
        case Move::HelmLeap:
            MoveX(facing_ * 1.5f * dt);
            if (verticalVelocity_ <= 0.0f || t >= data.duration) { StartMove(Move::HelmFall, 0.0f, false); return; }
            return;
        case Move::HelmFall:
            // 刀を振り下ろしながら一気に落ちる。着地したら着地の斬り
            verticalVelocity_ = (std::min)(verticalVelocity_, -6.0f) - gravity_ * dt;
            if (grounded_ || t >= data.duration) { StartMove(Move::HelmLand, 0.0f, false); return; }
            return;
        default:
            break;
        }

        if (t >= data.duration) EndAction();
    }

    void HunterPlayerController::UpdateRoll(float dt) {
        const float previous = moveTime_;
        moveTime_ += dt;
        auto progress = [&](float time) { return Smooth01((time - 0.02f) / (rollDuration_ * 0.84f)); };
        MoveX(facing_ * rollDistance_ * (progress(moveTime_) - progress(previous)));
        if (moveTime_ >= rollDuration_) EndAction();
    }

    void HunterPlayerController::UpdateGround(float dt, float moveX, bool rollPressed, bool rollHeld) {
        if (state_ == State::Crouch) {
            if (!rollHeld) state_ = State::Ground;
            return;     // しゃがみ中は動かない
        }
        // 止まっているときにスペース = しゃがみ
        if (rollPressed && std::fabs(moveX) <= 0.2f && grounded_) {
            state_ = State::Crouch;
            return;
        }
        if (std::fabs(moveX) > 0.2f) {
            facing_ = moveX < 0.0f ? -1.0f : 1.0f;
            MoveX(moveX * moveSpeed_ * dt);
            walkPhase_ += dt * 10.0f;
        }
    }

    void HunterPlayerController::UpdateGravity(float dt) {
        verticalVelocity_ -= gravity_ * dt;
        Vector3 position = owner.GetWorldPosition();
        grounded_ = false;
        if (MoveAxis(position, 1, verticalVelocity_ * dt)) {
            grounded_ = verticalVelocity_ < 0.0f;
            verticalVelocity_ = 0.0f;
        }
        owner.SetWorldPosition(position);
    }

    // ============================================================
    // 攻撃判定
    // ============================================================
    uint32_t HunterPlayerController::HitboxId(Hitbox hitbox) const {
        switch (hitbox) {
        case Hitbox::Front:  return hitFrontId_;
        case Hitbox::Thrust: return hitThrustId_;
        case Hitbox::Wide:   return hitWideId_;
        case Hitbox::Helm:   return hitHelmId_;
        default:             return 0;
        }
    }

    void HunterPlayerController::SetHitbox(Hitbox hitbox, bool active) {
        const uint32_t id = HitboxId(hitbox);
        if (id == 0) { if (!active) activeHitbox_ = Hitbox::None; return; }
        GameObject object = owner.WithId(id);
        if (active) {
            Vector3 position = HomeOf(id);
            position.x = facing_ * std::fabs(position.x);
            object.SetPosition(position);
            activeHitbox_ = hitbox;
        } else if (activeHitbox_ == hitbox) {
            activeHitbox_ = Hitbox::None;
        }
        if (object.IsActive() != active) object.SetActive(active);
    }

    void HunterPlayerController::UpdateHitbox(float dt) {
        if (state_ != State::Attack) { SetHitbox(activeHitbox_, false); return; }
        const MoveData& data = Hunter::GetMove(move_);
        const bool inWindow = data.hitbox != Hitbox::None && moveTime_ >= data.hitStart && moveTime_ < data.hitEnd;
        if (!inWindow) { SetHitbox(activeHitbox_, false); return; }
        if (activeHitbox_ != data.hitbox) SetHitbox(activeHitbox_, false);
        // 何度も当たる技は、間隔ごとに判定を 1 フレーム切って入れ直す
        if (data.multiHitInterval > 0.0f) {
            multiHitTimer_ += dt;
            if (multiHitTimer_ >= data.multiHitInterval) {
                multiHitTimer_ = 0.0f;
                SetHitbox(data.hitbox, false);
                return;
            }
        }
        SetHitbox(data.hitbox, true);
    }

    void HunterPlayerController::OnBladeHit(GameObject, GameObject target) {
        if (state_ != State::Attack) return;
        const MoveData& data = Hunter::GetMove(move_);
        float damage = data.damage * attackScale_;
        if (enhanced_) damage *= enhancedDamageScale_;

        // 当たった相手 (か、その親) の MonsterHealth を減らす
        uint32_t id = target.GetId();
        for (int guard = 0; guard < 16 && id != 0 && events; ++guard) {
            bool found = false;
            if (const auto* components = events->GetComponents(id)) {
                for (Component* c : *components) {
                    if (auto* health = dynamic_cast<MonsterHealth*>(c)) { health->TakeDamage(damage); found = true; break; }
                }
            }
            if (found) break;
            id = owner.WithId(id).GetParentId();
        }

        gauge_ = (std::min)(1.0f, gauge_ + data.gaugeGain);
        hitStop_ = (std::max)(hitStop_, data.hitStop);
        if (!hitConfirmed_) hitConfirmTime_ = moveTime_;
        hitConfirmed_ = true;
        Raise("Hunter.Hit");
    }

    // ============================================================
    // やられ判定 : ローリングの無敵中は消す。しゃがみ中は低い方
    // ============================================================
    void HunterPlayerController::UpdateHurtboxes() {
        const bool invincible = state_ == State::Roll && moveTime_ >= kRollInvincibleStart && moveTime_ < kRollInvincibleEnd;
        const bool crouch = state_ == State::Crouch;
        auto set = [this](uint32_t id, bool active) {
            if (id == 0) return;
            GameObject object = owner.WithId(id);
            if (object.IsActive() != active) object.SetActive(active);
        };
        set(hurtboxId_, !invincible && !crouch);
        set(hurtboxCrouchId_, !invincible && crouch);
    }

    // ============================================================
    // 見た目 : 刀の振り・体の向き・ローリング・しゃがみ
    // ============================================================
    void HunterPlayerController::UpdateVisuals(float dt, float moveX) {
        // ---- 刀 ----
        Hunter::BladeKey target{ 0.0f, kIdleBladeAngle, 0.0f, 0.0f };
        if (state_ == State::Attack) {
            const MoveData& data = Hunter::GetMove(move_);
            target = Hunter::SampleBlade(data, moveTime_);
            const float blend = Smooth01(moveTime_ / kBladeBlendTime);
            target.angle = moveStartBlade_.angle + (target.angle - moveStartBlade_.angle) * blend;
            target.sweep = moveStartBlade_.sweep + (target.sweep - moveStartBlade_.sweep) * blend;
            target.reach = moveStartBlade_.reach + (target.reach - moveStartBlade_.reach) * blend;
            blade_ = target;
        } else {
            if (state_ == State::Ground && std::fabs(moveX) > 0.2f) target.angle += 4.0f * std::sin(walkPhase_);
            if (state_ == State::Roll) target.angle = 60.0f;
            const float k = 1.0f - std::exp(-14.0f * dt);
            blade_.angle += (target.angle - blade_.angle) * k;
            blade_.sweep += (target.sweep - blade_.sweep) * k;
            blade_.reach += (target.reach - blade_.reach) * k;
        }
        if (swordPivotId_ != 0) {
            GameObject pivot = owner.WithId(swordPivotId_);
            Vector3 position = HomeOf(swordPivotId_);
            position.x = facing_ * (std::fabs(position.x) + blade_.reach);
            pivot.SetPosition(position);
            // 回転は Z (縦の振り) → Y (横の振り) の順。左向きは角度を反転する
            pivot.SetRotation(Vector3{ 0.0f, blade_.sweep * facing_, -blade_.angle * facing_ });
        }
        if (swordNormalId_ != 0 && owner.WithId(swordNormalId_).IsActive() == enhanced_) owner.WithId(swordNormalId_).SetActive(!enhanced_);
        if (swordSpiritId_ != 0 && owner.WithId(swordSpiritId_).IsActive() != enhanced_) owner.WithId(swordSpiritId_).SetActive(enhanced_);

        // ---- 体 ----
        if (bodyId_ != 0) {
            GameObject body = owner.WithId(bodyId_);
            const float targetYaw = -20.0f * facing_;       // 進む向きへ少し体を向ける
            bodyYaw_ += (targetYaw - bodyYaw_) * (1.0f - std::exp(-12.0f * dt));
            float spin = 0.0f, roll = 0.0f;
            Vector3 position = HomeOf(bodyId_);
            Vector3 scale{ 1.0f, 1.0f, 1.0f };
            if (state_ == State::Attack) {
                const MoveData& data = Hunter::GetMove(move_);
                if (data.bodySpin != 0.0f) spin = data.bodySpin * facing_ * Smooth01((moveTime_ - 0.25f) / 0.3f);
                if (move_ == Move::HelmLeap) roll = -360.0f * facing_ * Smooth01(moveTime_ / Hunter::GetMove(Move::HelmLeap).duration);
                if (move_ == Move::HelmLand) { scale = { 1.1f, 0.85f, 1.1f }; position.y -= 0.08f; }
            } else if (state_ == State::Roll) {
                roll = -360.0f * facing_ * Smooth01(moveTime_ / rollDuration_);
                scale = { 0.9f, 0.8f, 0.9f };
            } else if (state_ == State::Crouch) {
                scale = { 1.05f, 0.6f, 1.05f };
                position.y -= 0.24f;
            }
            body.SetRotation(Vector3{ 0.0f, bodyYaw_ + spin, roll });
            body.SetScale(scale);
            body.SetPosition(position);
        }
    }

    void HunterPlayerController::UpdateUI() {
        gaugeBar_.Set(gauge_);
        gaugeBar_.SetColor(gauge_ >= Hunter::kSpiritCost - 1e-4f ? kGaugeReadyColor : kGaugeColor);
        enhancedBar_.Set(enhanced_ && enhancedDuration_ > 0.0f ? enhancedTime_ / enhancedDuration_ : 0.0f);
        if (enhancedFrameId_ != 0) {
            GameObject frame = owner.WithId(enhancedFrameId_);
            if (frame.IsActive() != enhanced_) frame.SetActive(enhanced_);
        }
    }

    // ============================================================
    // 移動と壁・床 (Action2DPlayerController と同じ方法)
    // ============================================================
    bool HunterPlayerController::IsBlocked(const Vector3& position) const {
        if (useTileCollision_) {
            TileMap* map = TileMap::GetInstance();
            if (map && map->IntersectsSolidTiles(position, bodyHalfExtents_)) return true;
        }
        return useSceneColliders_ && events && events->OverlapSolid(position, bodyHalfExtents_, owner.GetId());
    }

    bool HunterPlayerController::MoveAxis(Vector3& position, int axis, float amount) const {
        if (std::fabs(amount) < 1e-7f) return false;
        auto offset = [axis](Vector3 p, float a) {
            if (axis == 0) p.x += a; else if (axis == 1) p.y += a; else p.z += a;
            return p;
        };
        if (!IsBlocked(offset(position, amount))) { position = offset(position, amount); return false; }
        float freeAmount = 0.0f, blockedAmount = amount;
        for (int i = 0; i < 10; ++i) {
            const float test = (freeAmount + blockedAmount) * 0.5f;
            if (IsBlocked(offset(position, test))) blockedAmount = test; else freeAmount = test;
        }
        position = offset(position, freeAmount);
        return true;
    }

    void HunterPlayerController::MoveX(float amount) {
        Vector3 position = owner.GetWorldPosition();
        MoveAxis(position, 0, amount);
        owner.SetWorldPosition(position);
    }

    void HunterPlayerController::Reflect(PropertyVisitor& v) {
        v.ObjectRef("body", bodyId_);
        v.ObjectRef("hurtbox", hurtboxId_);
        v.ObjectRef("hurtboxCrouch", hurtboxCrouchId_);
        v.ObjectRef("swordPivot", swordPivotId_);
        v.ObjectRef("swordNormal", swordNormalId_);
        v.ObjectRef("swordSpirit", swordSpiritId_);
        v.ObjectRef("hitFront", hitFrontId_);
        v.ObjectRef("hitThrust", hitThrustId_);
        v.ObjectRef("hitWide", hitWideId_);
        v.ObjectRef("hitHelm", hitHelmId_);
        v.ObjectRef("gaugeFill", gaugeFillId_);
        v.ObjectRef("enhancedFrame", enhancedFrameId_);
        v.ObjectRef("enhancedTimeFill", enhancedTimeFillId_);
        v.Key("leftKey", leftKey_);
        v.Key("rightKey", rightKey_);
        v.Key("rollKey", rollKey_);
        v.Key("attack1Key", attack1Key_);
        v.Key("attack2Key", attack2Key_);
        v.Key("attack3Key", attack3Key_);
        v.Bool("useGamePad", useGamePad_);
        v.Float("simultaneousWindow", simultaneousWindow_, 0.005f);
        v.Float("inputBuffer", inputBuffer_, 0.01f);
        v.Float("moveSpeed", moveSpeed_, 0.1f);
        v.Float("gravity", gravity_, 0.1f);
        v.Vec3("bodyHalfExtents", bodyHalfExtents_, 0.05f);
        v.Bool("useTileCollision", useTileCollision_);
        v.Bool("useSceneColliders", useSceneColliders_);
        v.Float("rollDistance", rollDistance_, 0.05f);
        v.Float("rollDuration", rollDuration_, 0.01f);
        v.Float("helmLeapSpeed", helmLeapSpeed_, 0.1f);
        v.Float("attackScale", attackScale_, 0.05f);
        v.Float("enhancedDamageScale", enhancedDamageScale_, 0.05f);
        v.Float("enhancedDuration", enhancedDuration_, 0.5f);
        v.Float("startGauge", startGauge_, 0.01f);
    }

    // ============================================================
    // HunterBlade
    // ============================================================
    void HunterBlade::OnTriggerEnter(GameObject other) {
        if (!targetTag_.empty() && other.GetTag() != targetTag_) return;
        if (!events) return;
        // 親をたどって、HunterPlayerController を探す
        uint32_t id = owner.GetParentId();
        for (int guard = 0; guard < 16 && id != 0; ++guard) {
            if (const auto* components = events->GetComponents(id)) {
                for (Component* c : *components) {
                    if (auto* hunter = dynamic_cast<HunterPlayerController*>(c)) { hunter->OnBladeHit(owner, other); return; }
                }
            }
            id = owner.WithId(id).GetParentId();
        }
    }

} // namespace EGGEngine
