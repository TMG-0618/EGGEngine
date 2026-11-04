#pragma once
// ============================================================
// ヒットエフェクト (画面に重ねる UI の画像で作る、当たった瞬間の閃光)
//
//   HitEffect     : エフェクトのまとまり (親)。当たったワールドの位置に毎フレーム付いていき、lifetime 秒で自分ごと消える。
//                   向き (Z 回転) で光の筋の傾きが決まる
//   HitFlashPart  : 子の UIImage に付ける部品。出てからの時間で大きさ (幅・高さ別々)・色の濃さが変わる。
//                   同じ丸い光の画像でも、幅を長く・高さを細くすると「光の筋」になる
//
//   使い方 : HUD (UICanvas) の子に HitEffect のオブジェクトを置いて非表示にしておく (ひな形)。
//           子に UIImage + HitFlashPart を並べる (下にあるほど手前)。
//           当たるたびに複製して Setup を呼ぶ:
//             スクリプト : Effects::ShowHit(ひな形, 当たった位置 [, 傾き (度), strong])
//             C++ : Instantiate してから FindComponent<HitEffect> の Setup
//           cameraId が 0 なら、今のゲーム用カメラを使う
// ============================================================
#include <algorithm>
#include <cmath>

#include "EGGEngine/Component/CameraComponents.h"
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Component/DamagePopup.h"   // WorldToUI

namespace EGGEngine {

    class HitFlashPart final : public Component {
    public:
        void Start() override {
            time_ = 0.0f;
            image_ = FindComponent<UIImageComponent>(owner);
            Apply();
        }

        void Update(float dt) override {
            time_ += dt;
            Apply();
        }

        void Reflect(PropertyVisitor& v) override {
            v.Float("delay", delay_, 0.005f);
            v.Float("lifetime", lifetime_, 0.005f);
            v.Float("startWidth", startWidth_, 1.0f);
            v.Float("startHeight", startHeight_, 1.0f);
            v.Float("endWidth", endWidth_, 1.0f);
            v.Float("endHeight", endHeight_, 1.0f);
            v.Float("fadeStart", fadeStart_, 0.01f);   // 0 〜 1 : 寿命のこの割合から薄くなり始める
            v.Color("color", color_);
        }

    private:
        void Apply() {
            if (!image_) return;
            const float t = time_ - delay_;
            if (t < 0.0f || t >= lifetime_) {
                image_->SetColor(Vector4{ color_.x, color_.y, color_.z, 0.0f });
                return;
            }
            const float u = t / (std::max)(lifetime_, 0.001f);
            const float grow = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);   // 出だしで一気に広がる
            image_->SetSize(startWidth_ + (endWidth_ - startWidth_) * grow, startHeight_ + (endHeight_ - startHeight_) * grow);
            const float fade = u <= fadeStart_ ? 1.0f : 1.0f - (u - fadeStart_) / (std::max)(1.0f - fadeStart_, 0.001f);
            image_->SetColor(Vector4{ color_.x, color_.y, color_.z, color_.w * (std::clamp)(fade, 0.0f, 1.0f) });
        }

        float delay_ = 0.0f;
        float lifetime_ = 0.2f;
        float startWidth_ = 60.0f, startHeight_ = 60.0f;
        float endWidth_ = 240.0f, endHeight_ = 240.0f;
        float fadeStart_ = 0.3f;
        Vector4 color_{ 1.0f, 1.0f, 1.0f, 1.0f };

        UIImageComponent* image_ = nullptr;
        float time_ = 0.0f;
    };

    class HitEffect final : public Component {
    public:
        void Start() override {
            time_ = 0.0f;
            ready_ = false;
        }

        // world : 当たった所。angle : 光の筋の傾き (度)。strong : 強い当たり (大きく出す)
        void Setup(const Vector3& world, uint32_t cameraId, float angle, bool strong) {
            world_ = world;
            cameraId_ = cameraId;
            if (cameraId_ == 0 && events) cameraId_ = events->GetActiveCameraObject();   // 今のゲーム用カメラ
            time_ = 0.0f;
            ready_ = true;
            const float s = strong ? strongScale_ : 1.0f;
            owner.SetScale(Vector3{ s, s, 1.0f });
            Vector3 rotation = owner.GetRotation();
            rotation.z = angle;
            owner.SetRotation(rotation);
            Place();
        }

        void Update(float dt) override {
            if (!ready_) return;
            time_ += dt;
            if (time_ >= lifetime_) {
                ready_ = false;
                Destroy(owner);
                return;
            }
            Place();
        }

        void Reflect(PropertyVisitor& v) override {
            v.Float("lifetime", lifetime_, 0.01f);
            v.Float("strongScale", strongScale_, 0.05f);
        }

    private:
        void Place() {
            GameObject cameraObject = owner.WithId(cameraId_);
            Vector2 screen{};
            if (!WorldToUI(cameraObject, FindComponent<CameraComponent>(cameraObject), world_, screen)) return;
            owner.SetWorldPosition(Vector3{ screen.x, screen.y, 0.0f });
        }

        float lifetime_ = 0.35f;
        float strongScale_ = 1.35f;

        Vector3 world_{};
        uint32_t cameraId_ = 0;
        float time_ = 0.0f;
        bool ready_ = false;
    };

} // namespace EGGEngine
