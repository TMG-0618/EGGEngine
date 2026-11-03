#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/UI/UIGauge.h"
#include "Assets/NativeComponents/HunterPlayerController.h"

namespace EGGEngine {

    // BehaviorTreeAgent からの AI.* イベントを、2Dボスの移動・攻撃に変換する。
    class Boss2DCombatController : public Component {
    public:
        void Start() override {
            mode_ = Mode::Idle;
            modeTime_ = 0.0f;
            lockedZ_ = owner.GetWorldPosition().z;
            owner.WithId(meleeHitboxId_).SetActive(false);
            owner.WithId(chargeHitboxId_).SetActive(false);
        }

        void OnEvent(const std::string& event, GameObject) override {
            if (event.rfind("AI.", 0) != 0 || modeTime_ > 0.0f) return;
            const std::string action = event.substr(3);
            const float distance = DistanceToTarget();
            if (action == "FarObserve") {
                mode_ = Mode::FarObserve;
                modeTime_ = 1.45f;
            } else if (action == "CloseObserve" || (action == "Melee" && distance > meleeRange_)
                || (action == "Charge" && distance > chargeRange_)) {
                mode_ = Mode::CloseObserve;
                modeTime_ = 1.45f;
            } else if (action == "ApproachMelee") {
                mode_ = Mode::ApproachMelee;
                modeTime_ = 1.25f;
            } else if (action == "Shoot") {
                FireProjectile();
                mode_ = Mode::Recover;
                modeTime_ = 1.2f;
            } else if (action == "Melee") {
                owner.WithId(meleeHitboxId_).SetActive(true);
                mode_ = Mode::Melee;
                modeTime_ = 0.48f;
            } else if (action == "Charge") {
                const Vector3 target = owner.WithId(targetId_).GetWorldPosition();
                const Vector3 here = owner.GetWorldPosition();
                const float dx = target.x - here.x;
                chargeDirection_ = Vector3{ dx < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f };
                mode_ = Mode::ChargeWindup;
                modeTime_ = 0.62f;
            }
        }

        void Update(float dt) override {
            if (mode_ == Mode::Idle) return;
            modeTime_ = (std::max)(0.0f, modeTime_ - dt);

            if (mode_ == Mode::FarObserve) {
                MoveToPreferredFarBand(dt);
            } else if (mode_ == Mode::CloseObserve) {
                MoveTowardTarget(dt, closeRange_);
            } else if (mode_ == Mode::ApproachMelee) {
                MoveTowardTarget(dt, meleeApproachRange_);
            } else if (mode_ == Mode::ChargeDash) {
                owner.Translate(chargeDirection_ * (chargeSpeed_ * dt));
            }

            Vector3 position = owner.GetWorldPosition();
            position.z = lockedZ_;
            owner.SetWorldPosition(position);

            if (mode_ == Mode::ChargeWindup && modeTime_ <= 0.0f) {
                mode_ = Mode::ChargeDash;
                modeTime_ = chargeDuration_;
                owner.WithId(chargeHitboxId_).SetActive(true);
            } else if ((mode_ == Mode::Melee || mode_ == Mode::ChargeDash || mode_ == Mode::Recover)
                && modeTime_ <= 0.0f) {
                owner.WithId(meleeHitboxId_).SetActive(false);
                owner.WithId(chargeHitboxId_).SetActive(false);
                mode_ = Mode::Idle;
            } else if ((mode_ == Mode::FarObserve || mode_ == Mode::CloseObserve || mode_ == Mode::ApproachMelee) && modeTime_ <= 0.0f) {
                mode_ = Mode::Idle;
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.ObjectRef("target", targetId_);
            v.ObjectRef("projectile", projectileId_);
            v.ObjectRef("meleeHitbox", meleeHitboxId_);
            v.ObjectRef("chargeHitbox", chargeHitboxId_);
            v.Float("closeRange", closeRange_, 0.1f);
            v.Float("meleeRange", meleeRange_, 0.1f);
            v.Float("meleeApproachRange", meleeApproachRange_, 0.1f);
            v.Float("chargeRange", chargeRange_, 0.1f);
            v.Float("closeSpeed", closeSpeed_, 0.1f);
            v.Float("farSpeed", farSpeed_, 0.1f);
            v.Float("chargeSpeed", chargeSpeed_, 0.1f);
        }

    private:
        enum class Mode { Idle, FarObserve, CloseObserve, ApproachMelee, Recover, Melee, ChargeWindup, ChargeDash };

        float DistanceToTarget() const {
            const Vector3 a = owner.GetWorldPosition();
            const Vector3 b = owner.WithId(targetId_).GetWorldPosition();
            return std::fabs(b.x - a.x);
        }

        void MoveTowardTarget(float dt, float stopDistance) {
            const Vector3 target = owner.WithId(targetId_).GetWorldPosition();
            Vector3 here = owner.GetWorldPosition();
            const float dx = target.x - here.x;
            const float distance = std::fabs(dx);
            if (distance <= 1.0e-4f) return;
            if (distance <= stopDistance) return;
            const float amount = (std::min)(closeSpeed_ * dt, distance - stopDistance);
            here.x += (dx < 0.0f ? -1.0f : 1.0f) * amount;
            owner.SetWorldPosition(here);
        }

        void MoveToPreferredFarBand(float dt) {
            const Vector3 target = owner.WithId(targetId_).GetWorldPosition();
            Vector3 here = owner.GetWorldPosition();
            const float dx = here.x - target.x;
            const float distance = std::fabs(dx);
            if (distance <= 1.0e-4f) return;
            const float radial = distance < farMinDistance_ ? 1.0f
                : (distance > farMaxDistance_ ? -1.0f : 0.0f);
            if (radial == 0.0f) return;
            const float amount = farSpeed_ * dt * radial;
            here.x += (dx < 0.0f ? -1.0f : 1.0f) * amount;
            owner.SetWorldPosition(here);
        }

        void FireProjectile() {
            GameObject projectile = owner.WithId(projectileId_);
            if (!projectile.IsValid()) return;
            const Vector3 here = owner.GetWorldPosition();
            projectile.SetWorldPosition({ here.x, here.y + 0.2f, here.z });
            projectile.SetActive(true);
            Raise("BossProjectile.Launch");
        }

        uint32_t targetId_ = 0;
        uint32_t projectileId_ = 0;
        uint32_t meleeHitboxId_ = 0;
        uint32_t chargeHitboxId_ = 0;
        float closeRange_ = 3.8f;
        float meleeRange_ = 4.8f;
        float meleeApproachRange_ = 2.2f;
        float chargeRange_ = 12.0f;
        float closeSpeed_ = 4.2f;
        float farSpeed_ = 3.2f;
        float chargeSpeed_ = 17.0f;
        float farMinDistance_ = 9.0f;
        float farMaxDistance_ = 13.0f;
        float chargeDuration_ = 0.52f;
        float modeTime_ = 0.0f;
        Mode mode_ = Mode::Idle;
        Vector3 chargeDirection_{ -1.0f, 0.0f, 0.0f };
        float lockedZ_ = 0.0f;
    };

    // 発射後にプレイヤー位置へ向かって飛ぶ弾。衝突時はイベントを送って消える。
    class BossProjectile : public Component {
    public:
        void OnEvent(const std::string& event, GameObject sender) override {
            if (event == "Quest.End") {
                ending_ = true;
                owner.SetActive(false);
                return;
            }
            if (ending_) return;
            if (event != "BossProjectile.Launch") return;
            const Vector3 origin = sender.GetWorldPosition();
            const Vector3 target = owner.WithId(targetId_).GetWorldPosition();
            const float dx = target.x - origin.x;
            const float length = std::fabs(dx);
            if (length <= 1.0e-4f) return;
            owner.SetWorldPosition({ origin.x, origin.y + 0.2f, origin.z });
            velocity_ = { (dx < 0.0f ? -1.0f : 1.0f) * speed_, 0.0f, 0.0f };
            lifeLeft_ = lifetime_;
            owner.SetActive(true);
        }

        void Update(float dt) override {
            if (!owner.IsActive()) return;
            owner.Translate(velocity_ * dt);
            lifeLeft_ -= dt;
            if (lifeLeft_ <= 0.0f) owner.SetActive(false);
        }

        void OnTriggerEnter(GameObject other) override {
            if (other.GetTag() != "Player") return;
            Raise("Boss.ProjectileHit");
            owner.SetActive(false);
        }

        void Reflect(PropertyVisitor& v) override {
            v.ObjectRef("target", targetId_);
            v.Float("speed", speed_, 0.1f);
            v.Float("lifetime", lifetime_, 0.1f);
        }

    private:
        uint32_t targetId_ = 0;
        float speed_ = 12.0f;
        float lifetime_ = 3.0f;
        float lifeLeft_ = 0.0f;
        Vector3 velocity_{};
        bool ending_ = false;
    };

    // ボスの弾・近接・突進イベントを受け取るプレイヤー側の HP。
    //   ・体力は UIGauge の "Player HP" (max / data) に出る。HUD の画像に UIGauge を付けて max / data に "Player HP" を選ぶ
    //     (UIGauge は画像を切り取って縮めるので、後で画像に差し替えてもそのまま使える)
    //   ・当たると、同じオブジェクトの HunterPlayerController を攻撃してきた相手と反対へ吹き飛ばす
    //   ・"Player.Damaged" / "Player.Defeated" を出す
    //   ・"Player.HitBy:<当てたオブジェクトの名前>" も出す (どの攻撃に当たったかで音を変える用。例 : "Player.HitBy:Boss Scratch Area")
    class BossFightPlayerHealth : public Component {
    public:
        void Start() override {
            current_ = health_;
            invulnerabilityLeft_ = 0.0f;
            maxGauge_ = std::make_unique<UIGauge::Max>("Player HP", health_);
            dataGauge_ = std::make_unique<UIGauge::Data>("Player HP", current_);
        }

        void Update(float dt) override { invulnerabilityLeft_ = (std::max)(0.0f, invulnerabilityLeft_ - dt); }

        void OnEvent(const std::string& event, GameObject sender) override {
            // 回復 : "Player.Heal:<最大体力に対する割合>" (回復薬のスクリプトが出す。例 "Player.Heal:0.333")
            static const std::string kHeal = "Player.Heal:";
            if (event.rfind(kHeal, 0) == 0) {
                if (current_ <= 0.0f) return;
                const float ratio = std::strtof(event.c_str() + kHeal.size(), nullptr);
                if (!(ratio > 0.0f)) return;
                current_ = (std::min)(health_, current_ + health_ * ratio);
                Raise("Player.Healed");
                return;
            }
            if (event != "Boss.ProjectileHit" && event != "Boss.MeleeHit" && event != "Boss.ChargeHit") return;
            if (invulnerabilityLeft_ > 0.0f || current_ <= 0.0f) return;
            HunterPlayerController* hunter = nullptr;
            for (Component* c : siblings) if ((hunter = dynamic_cast<HunterPlayerController*>(c))) break;
            if (hunter && hunter->IsKnocked()) return;     // 吹き飛んでいる間は当たらない
            current_ = (std::max)(0.0f, current_ - damage_);
            invulnerabilityLeft_ = invulnerabilityDuration_;
            Raise("Player.Damaged");
            if (sender.IsValid()) Raise("Player.HitBy:" + sender.GetName());
            if (current_ <= 0.0f) {
                Raise("Player.Defeated");
                return;
            }
            if (hunter && sender.IsValid()) hunter->TakeHit(sender.GetWorldPosition().x);
        }

        float GetHealth() const { return current_; }

        void Reflect(PropertyVisitor& v) override {
            v.Float("health", health_, 0.1f);           // 最大の体力 (始めはこの値)
            v.Float("damagePerHit", damage_, 0.1f);
            v.Float("invulnerabilityDuration", invulnerabilityDuration_, 0.05f);
        }

    private:
        float health_ = 5.0f;
        float damage_ = 1.0f;
        float invulnerabilityDuration_ = 0.7f;
        float invulnerabilityLeft_ = 0.0f;
        float current_ = 5.0f;
        std::unique_ptr<UIGauge::Max> maxGauge_;
        std::unique_ptr<UIGauge::Data> dataGauge_;
    };

} // namespace EGGEngine
