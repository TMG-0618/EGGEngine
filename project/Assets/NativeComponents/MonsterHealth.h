#pragma once
// ============================================================
// MonsterHealth : モンスター (ボス) の体力
//   TakeDamage で減る。0 になると "Monster.Defeated" を出す (送り主はこのオブジェクト)。
//   hpBarFill に UIImage を指定すると、体力に合わせて左から縮むバーになる。
//   gaugeName を入れると、その名前で体力 (UIGauge の max / data) を登録する。UIGauge や UINeonLine (心電図) の
//   max / data にその名前を選ぶと、体力に合わせて動く (例 : "Monster HP")
//
// UIFillBar : UIImage を「左端を固定して横に縮むバー」として使うための小道具
//   (UIImage は真ん中が位置なので、幅に合わせて位置もずらす。0 のときは消す)
// ============================================================
#include <algorithm>
#include <string>
#include <memory>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/UI/UIGauge.h"

namespace EGGEngine {

    struct UIFillBar {
        GameObject object;
        UIImageComponent* image = nullptr;
        float fullWidth = 0.0f;
        float height = 0.0f;
        float left = 0.0f;

        bool Init(IEventSink* events, GameObject target) {
            object = target;
            image = nullptr;
            if (!events || !target.IsValid() || target.GetId() == 0) return false;
            if (const auto* components = events->GetComponents(target.GetId())) {
                for (Component* c : *components) {
                    if (auto* found = dynamic_cast<UIImageComponent*>(c)) { image = found; break; }
                }
            }
            if (!image || image->GetWidth() <= 0.0f) { image = nullptr; return false; }
            fullWidth = image->GetWidth();
            height = image->GetHeight();
            left = target.GetPosition().x - fullWidth * 0.5f;
            return true;
        }

        void Set(float ratio) {
            if (!image) return;
            ratio = (std::clamp)(ratio, 0.0f, 1.0f);
            const float width = fullWidth * ratio;
            // UIImage は幅 0 以下だと画像の大きさになるので、空のときは消す
            if (width < 0.5f) { object.SetActive(false); return; }
            object.SetActive(true);
            image->SetSize(width, height);
            Vector3 position = object.GetPosition();
            position.x = left + width * 0.5f;
            object.SetPosition(position);
        }

        void SetColor(const Vector4& color) { if (image) image->SetColor(color); }
    };

    class MonsterHealth final : public Component {
    public:
        void Start() override {
            health_ = maxHealth_;
            defeated_ = false;
            barReady_ = false;
            // 体力を名前で登録する (このコンポーネントが消えると、登録も消える)
            gaugeMax_.reset();
            gaugeData_.reset();
            if (!gaugeName_.empty()) {
                gaugeMax_ = std::make_unique<UIGauge::Max>(gaugeName_, maxHealth_);
                gaugeData_ = std::make_unique<UIGauge::Data>(gaugeName_, health_);
            }
        }

        void Update(float) override {
            if (!barReady_) {
                barReady_ = true;
                bar_.Init(events, owner.WithId(hpBarFillId_));
                bar_.Set(Ratio());
            }
        }

        void TakeDamage(float amount) {
            if (defeated_ || amount <= 0.0f) return;
            health_ = (std::max)(0.0f, health_ - amount);
            bar_.Set(Ratio());
            Raise("Monster.Damaged");
            if (health_ <= 0.0f) {
                defeated_ = true;
                Raise("Monster.Defeated");
            }
        }

        // 満タンに戻す (訓練用の的など)
        void Restore() {
            health_ = maxHealth_;
            defeated_ = false;
            bar_.Set(Ratio());
        }

        float GetHealth() const { return health_; }
        float Ratio() const { return maxHealth_ > 0.0f ? health_ / maxHealth_ : 0.0f; }
        bool IsDefeated() const { return defeated_; }

        void Reflect(PropertyVisitor& v) override {
            v.Float("maxHealth", maxHealth_, 1.0f);
            v.ObjectRef("hpBarFill", hpBarFillId_);
            v.String("gaugeName", gaugeName_);
        }

    private:
        float maxHealth_ = 1200.0f;
        uint32_t hpBarFillId_ = 0;
        float health_ = 1200.0f;
        bool defeated_ = false;
        bool barReady_ = false;
        UIFillBar bar_;
        std::string gaugeName_;
        std::unique_ptr<UIGauge::Max> gaugeMax_;
        std::unique_ptr<UIGauge::Data> gaugeData_;
    };

} // namespace EGGEngine
