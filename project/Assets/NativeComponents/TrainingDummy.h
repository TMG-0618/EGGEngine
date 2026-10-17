#pragma once
// ============================================================
// TrainingDummy : 訓練場の的 (同じオブジェクトに MonsterHealth と、タグ Enemy のトリガーコライダーを付ける)
//
//   ・攻撃を受けると揺れる (このオブジェクトの Z 回転)
//   ・倒れない : refillDelay 秒攻撃されなければ体力が満タンに戻る (体力が半分を切ったらすぐ戻る)
//   ・連続して当てたダメージの合計を "<totalEvent>:<値>" のイベントで出す
//     (UIText の bindEvent に totalEvent を入れると表示できる)。comboReset 秒当てないと 0 に戻る
// ============================================================
#include <algorithm>
#include <cmath>
#include <string>

#include "EGGEngine/Component/Component.h"
#include "Assets/NativeComponents/MonsterHealth.h"

namespace EGGEngine {

    class TrainingDummy final : public Component {
    public:
        void Start() override {
            baseRotation_ = owner.GetRotation();
            wobble_ = 0.0f;
            idle_ = 0.0f;
            total_ = 0.0f;
            lastHealth_ = -1.0f;
            time_ = 0.0f;
            Raise(totalEvent_ + ":0");
        }

        void Update(float dt) override {
            time_ += dt;
            idle_ += dt;
            MonsterHealth* health = nullptr;
            for (Component* c : siblings) if ((health = dynamic_cast<MonsterHealth*>(c))) break;
            if (health) {
                const float now = health->GetHealth();
                if (lastHealth_ >= 0.0f && now < lastHealth_) {
                    // 当たった
                    total_ += lastHealth_ - now;
                    wobble_ = 1.0f;
                    idle_ = 0.0f;
                    Raise(totalEvent_ + ":" + std::to_string(static_cast<int>(std::lround(total_))));
                }
                if (health->Ratio() < 0.5f || (idle_ >= refillDelay_ && health->Ratio() < 1.0f)) health->Restore();
                lastHealth_ = health->GetHealth();
            }
            if (idle_ >= comboReset_ && total_ > 0.0f) {
                total_ = 0.0f;
                Raise(totalEvent_ + ":0");
            }
            // 揺れ : 当たった瞬間に大きく、だんだん小さく
            wobble_ = (std::max)(0.0f, wobble_ - dt * 2.2f);
            Vector3 rotation = baseRotation_;
            rotation.z += std::sin(time_ * 26.0f) * wobbleAngle_ * wobble_ * wobble_;
            owner.SetRotation(rotation);
        }

        void Reflect(PropertyVisitor& v) override {
            v.Float("refillDelay", refillDelay_, 0.1f);
            v.Float("comboReset", comboReset_, 0.1f);
            v.Float("wobbleAngle", wobbleAngle_, 0.5f);
            v.String("totalEvent", totalEvent_);
        }

    private:
        float refillDelay_ = 3.0f;
        float comboReset_ = 3.0f;
        float wobbleAngle_ = 8.0f;
        std::string totalEvent_ = "Training.TotalDamage";

        Vector3 baseRotation_{};
        float wobble_ = 0.0f;
        float idle_ = 0.0f;
        float total_ = 0.0f;
        float lastHealth_ = -1.0f;
        float time_ = 0.0f;
    };

} // namespace EGGEngine
