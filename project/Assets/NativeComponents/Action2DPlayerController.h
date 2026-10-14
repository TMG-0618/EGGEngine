#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/TileMap/TileMap.h"

namespace EGGEngine {

    // XY面を走り、Zで手前・奥へ移動するアクション用プレイヤー制御。
    // 壁・床として扱うもの :
    //   ・タイルの hasCollision (useTileCollision)
    //   ・シーンのコライダーのうちトリガーでないもの (useSceneColliders)。円柱 (Cylinder) の足場なども乗れる
    // 自分 (と子) のコライダーは判定に使わない。トリガーは今まで通りイベント用。
    class Action2DPlayerController : public Component {
    public:
        void Start() override {
            lockedPosition_ = owner.GetWorldPosition();
            verticalVelocity_ = 0.0f;
            attackTimeLeft_ = 0.0f;
            attackCooldownLeft_ = 0.0f;
            grounded_ = false;
            SetAttackHitbox(false);
        }

        void Update(float dt) override {
            dt = (std::clamp)(dt, 0.0f, 0.05f);
            if (dt <= 0.0f || !owner.IsValid()) return;

            Input* input = Input::GetInstance();
            Vector3 position = owner.GetWorldPosition();
            float moveX = 0.0f;
            float moveZ = 0.0f;
            if (input->IsKeyDown(leftKey_)) moveX -= 1.0f;
            if (input->IsKeyDown(rightKey_)) moveX += 1.0f;
            if (input->IsKeyDown(nearKey_)) moveZ -= 1.0f;
            if (input->IsKeyDown(farKey_)) moveZ += 1.0f;
            if (useGamePad_ && input->IsGamePadConnected()) {
                const float padX = input->GetLeftStickX();
                const float padY = input->GetLeftStickY();
                if (std::fabs(padX) > 0.2f) moveX += padX;
                if (std::fabs(padY) > 0.2f) moveZ += padY;
            }
            const float moveLength = std::sqrt(moveX * moveX + moveZ * moveZ);
            if (moveLength > 1.0f) { moveX /= moveLength; moveZ /= moveLength; }
            if (std::fabs(moveX) > 0.01f) facingSign_ = moveX < 0.0f ? -1.0f : 1.0f;

            MoveAxis(position, 0, moveX * moveSpeed_ * dt);
            MoveAxis(position, 2, moveZ * depthSpeed_ * dt);

            const bool jumpPressed = input->IsKeyTriggered(jumpKey_)
                || (useGamePad_ && input->IsGamePadConnected()
                    && input->IsGamePadButtonTriggered(ParseGamePadButton(jumpGamePadButton_)));
            if (grounded_ && jumpPressed) {
                verticalVelocity_ = jumpSpeed_;
                grounded_ = false;
                Raise("Action2D.Jump");
            }
            verticalVelocity_ -= gravity_ * dt;
            grounded_ = false;
            const bool hitVertical = MoveAxis(position, 1, verticalVelocity_ * dt);
            if (hitVertical) {
                grounded_ = verticalVelocity_ < 0.0f;
                verticalVelocity_ = 0.0f;
            }

            if (lockX_) position.x = lockedPosition_.x;
            if (lockY_) position.y = lockedPosition_.y;
            if (lockZ_) position.z = lockedPosition_.z;

            owner.SetWorldPosition(position);

            attackCooldownLeft_ = (std::max)(0.0f, attackCooldownLeft_ - dt);
            const bool attackPressed = input->IsKeyTriggered(attackKey_)
                || (useGamePad_ && input->IsGamePadConnected()
                    && input->IsGamePadButtonTriggered(ParseGamePadButton(attackGamePadButton_)));
            if (attackPressed && attackCooldownLeft_ <= 0.0f) {
                attackTimeLeft_ = attackDuration_;
                attackCooldownLeft_ = attackCooldown_;
                SetAttackHitbox(true);
                Raise("Action2D.Attack");
            } else if (attackTimeLeft_ > 0.0f) {
                attackTimeLeft_ = (std::max)(0.0f, attackTimeLeft_ - dt);
                if (attackTimeLeft_ == 0.0f) SetAttackHitbox(false);
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.Float("moveSpeed", moveSpeed_, 0.1f);
            v.Float("depthSpeed", depthSpeed_, 0.1f);
            v.Float("gravity", gravity_, 0.1f);
            v.Float("jumpSpeed", jumpSpeed_, 0.1f);
            v.Vec3("bodyHalfExtents", bodyHalfExtents_, 0.05f);
            v.Key("leftKey", leftKey_);
            v.Key("rightKey", rightKey_);
            v.Key("nearKey", nearKey_);
            v.Key("farKey", farKey_);
            v.Key("jumpKey", jumpKey_);
            v.Key("attackKey", attackKey_);
            v.Bool("useGamePad", useGamePad_);
            v.Bool("lockX", lockX_);
            v.Bool("lockY", lockY_);
            v.Bool("lockZ", lockZ_);
            v.Bool("useTileCollision", useTileCollision_);
            v.Bool("useSceneColliders", useSceneColliders_);
            v.Choice("jumpGamePadButton", jumpGamePadButton_, GamePadButtonOptions());
            v.Choice("attackGamePadButton", attackGamePadButton_, GamePadButtonOptions());
            v.ObjectRef("attackHitbox", attackHitboxId_);
            v.Vec3("attackOffset", attackOffset_, 0.05f);
            v.Float("attackDuration", attackDuration_, 0.01f);
            v.Float("attackCooldown", attackCooldown_, 0.01f);
        }

    private:
        static const std::vector<std::string>& GamePadButtonOptions() {
            static const std::vector<std::string> options{ "A", "B", "X", "Y", "LB", "RB", "Start", "Back" };
            return options;
        }

        static Input::GamePadButton ParseGamePadButton(const std::string& name) {
            if (name == "B") return Input::GamePadButton::B;
            if (name == "X") return Input::GamePadButton::X;
            if (name == "Y") return Input::GamePadButton::Y;
            if (name == "LB") return Input::GamePadButton::LeftShoulder;
            if (name == "RB") return Input::GamePadButton::RightShoulder;
            if (name == "Start") return Input::GamePadButton::Start;
            if (name == "Back") return Input::GamePadButton::Back;
            return Input::GamePadButton::A;
        }

        bool IsBlocked(const Vector3& position) const {
            if (useTileCollision_) {
                TileMap* map = TileMap::GetInstance();
                if (map && map->IntersectsSolidTiles(position, bodyHalfExtents_)) return true;
            }
            // シーンのコライダー (トリガー以外)。自分と子孫は除く
            return useSceneColliders_ && events && events->OverlapSolid(position, bodyHalfExtents_, owner.GetId());
        }

        // 衝突した軸だけを手前で止めて、残りの軸の移動は通す。
        bool MoveAxis(Vector3& position, int axis, float amount) const {
            if (std::fabs(amount) < 1e-7f) return false;
            Vector3 candidate = position;
            if (axis == 0) candidate.x += amount;
            else if (axis == 1) candidate.y += amount;
            else candidate.z += amount;
            if (!IsBlocked(candidate)) {
                position = candidate;
                return false;
            }

            float freeAmount = 0.0f;
            float blockedAmount = amount;
            for (int i = 0; i < 10; ++i) {
                const float testAmount = (freeAmount + blockedAmount) * 0.5f;
                candidate = position;
                if (axis == 0) candidate.x += testAmount;
                else if (axis == 1) candidate.y += testAmount;
                else candidate.z += testAmount;
                if (IsBlocked(candidate)) blockedAmount = testAmount;
                else freeAmount = testAmount;
            }
            if (axis == 0) position.x += freeAmount;
            else if (axis == 1) position.y += freeAmount;
            else position.z += freeAmount;
            return true;
        }

        void SetAttackHitbox(bool active) {
            if (attackHitboxId_ == 0) return;
            GameObject hitbox = owner.WithId(attackHitboxId_);
            hitbox.SetPosition({ attackOffset_.x * facingSign_, attackOffset_.y, attackOffset_.z });
            hitbox.SetActive(active);
        }

        float moveSpeed_ = 5.0f;
        float depthSpeed_ = 3.0f;
        float gravity_ = 20.0f;
        float jumpSpeed_ = 8.0f;
        Vector3 bodyHalfExtents_{ 0.45f, 0.6f, 0.35f };
        uint8_t leftKey_ = DIK_A;
        uint8_t rightKey_ = DIK_D;
        uint8_t nearKey_ = DIK_Q;
        uint8_t farKey_ = DIK_E;
        uint8_t jumpKey_ = DIK_SPACE;
        uint8_t attackKey_ = DIK_J;
        bool useGamePad_ = true;
        bool lockX_ = false;
        bool lockY_ = false;
        bool lockZ_ = false;
        bool useTileCollision_ = true;
        bool useSceneColliders_ = true;
        std::string jumpGamePadButton_ = "A";
        std::string attackGamePadButton_ = "X";
        uint32_t attackHitboxId_ = 0;
        Vector3 attackOffset_{ 0.8f, 0.0f, 0.0f };
        float attackDuration_ = 0.18f;
        float attackCooldown_ = 0.35f;

        float verticalVelocity_ = 0.0f;
        float attackTimeLeft_ = 0.0f;
        float attackCooldownLeft_ = 0.0f;
        bool grounded_ = false;
        float facingSign_ = 1.0f;
        Vector3 lockedPosition_{};
    };

} // namespace EGGEngine
