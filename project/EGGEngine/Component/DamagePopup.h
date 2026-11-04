#pragma once
// ============================================================
// DamagePopup : 攻撃が当たったときに出るダメージの数字 (UIText に付ける)
//
//   ・HUD (UICanvas) の子に UIText + DamagePopup のオブジェクトを 1 つ置いて、非表示 (Active オフ) にしておく。
//     これが「ひな形」。当たるたびに複製して Setup を呼ぶ:
//       スクリプト : Effects::ShowDamage(ひな形, 当たった位置, ダメージ [, strong])
//       Kit の Health : damagePopup にひな形を選ぶと、ダメージを受けるたびに出る
//       C++ : Instantiate してから FindComponent<DamagePopup> の Setup
//   ・cameraId が 0 なら、今のゲーム用カメラ (IEventSink::GetActiveCameraObject) を使う
//   ・数字はワールドの当たった所に付いていく (毎フレーム、カメラで画面の位置に直す)。
//     ぽんと大きくなって出て、少し上がりながら消える。消えたら自分を消す
//   ・SetupStacked : 連続ヒット用 (多段ヒット)。stackIndex 段目ほど上から出て (1 段ずつ上に登っていく)、
//     左右に stackJitter ピクセルまでランダムにぶれる
//
// WorldToUI : ワールド座標を、UI の座標 (基準解像度 1280 x 720 のピクセル。左上が原点) に直す
// ============================================================
#include <algorithm>
#include <cmath>
#include <string>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Component/CameraComponents.h"
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    // cameraObject : CameraComponent が付いたオブジェクト。カメラの後ろなら false
    inline bool WorldToUI(GameObject cameraObject, const CameraComponent* camera, const Vector3& world, Vector2& out) {
        if (!camera || !cameraObject.IsValid()) return false;
        const Matrix4x4 view = Matrix4x4::Inverse(cameraObject.GetWorldMatrix());
        const Vector3 inView = Matrix4x4::Transform(world, view);
        if (inView.z <= camera->GetNearZ()) return false;
        const float aspect = UIPlatform::kReferenceWidth / UIPlatform::kReferenceHeight;
        const Matrix4x4 projection = Camera::ApplyScreenCenter(
            Matrix4x4::MakePerspectiveFovMatrix(camera->GetFovRadians(), aspect, camera->GetNearZ(), camera->GetFarZ()),
            camera->GetScreenCenter());
        const Vector3 ndc = Matrix4x4::Transform(inView, projection);
        out.x = (ndc.x * 0.5f + 0.5f) * UIPlatform::kReferenceWidth;
        out.y = (0.5f - ndc.y * 0.5f) * UIPlatform::kReferenceHeight;
        return true;
    }

    class DamagePopup final : public Component {
    public:
        void Start() override {
            time_ = 0.0f;
            ready_ = false;
        }

        // world : 数字を出すワールドの位置。cameraId : CameraComponent の付いたオブジェクト
        // strong : 強化中など、目立たせたいとき (色が strongColor になる)
        void Setup(const Vector3& world, uint32_t cameraId, int damage, bool strong) {
            static int counter = 0;
            jitter_ = static_cast<float>((counter++ % 5) - 2) * 12.0f;     // 重ならないように少し左右へずらす
            stackOffset_ = 0.0f;
            Begin(world, cameraId, damage, strong);
        }

        // 連続ヒット用。stackIndex (0, 1, 2 …) 段目ほど上に出す。左右はランダムにぶらす
        void SetupStacked(const Vector3& world, uint32_t cameraId, int damage, bool strong, int stackIndex) {
            static uint32_t seed = 0x9E3779B9u;
            seed = seed * 1664525u + 1013904223u;                           // 軽い乱数 (見た目用)
            const float random = static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
            jitter_ = random * stackJitter_;
            stackOffset_ = stackStep_ * static_cast<float>((std::max)(0, stackIndex));
            Begin(world, cameraId, damage, strong);
        }

    private:
        void Begin(const Vector3& world, uint32_t cameraId, int damage, bool strong) {
            world_ = world;
            cameraId_ = cameraId;
            if (cameraId_ == 0 && events) cameraId_ = events->GetActiveCameraObject();   // 今のゲーム用カメラ
            time_ = 0.0f;
            ready_ = true;
            color_ = strong ? strongColor_ : normalColor_;
            if (auto* text = FindComponent<UITextComponent>(owner)) {
                text->SetContent(std::to_string(damage));
                text->SetColor(color_);
            }
            Place();
        }

    public:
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
            v.Float("rise", rise_, 1.0f);
            v.Color("normalColor", normalColor_);
            v.Color("strongColor", strongColor_);
            v.Float("stackStep", stackStep_, 0.5f);
            v.Float("stackJitter", stackJitter_, 0.5f);
        }

    private:
        void Place() {
            GameObject cameraObject = owner.WithId(cameraId_);
            Vector2 screen{};
            if (!WorldToUI(cameraObject, FindComponent<CameraComponent>(cameraObject), world_, screen)) return;
            const float u = (std::clamp)(time_ / (std::max)(lifetime_, 0.01f), 0.0f, 1.0f);
            const float rise = rise_ * (1.0f - (1.0f - u) * (1.0f - u));
            // ぽんと大きくなって出てから、元の大きさへ
            float pop = 1.0f;
            if (time_ < 0.07f) pop = 1.0f + 0.7f * (time_ / 0.07f);
            else pop = 1.0f + 0.7f * (std::max)(0.0f, 1.0f - (time_ - 0.07f) / 0.12f);
            owner.SetScale(Vector3{ pop, pop, 1.0f });
            owner.SetWorldPosition(Vector3{ screen.x + jitter_, screen.y - rise - stackOffset_, 0.0f });
            // 後ろの 35% で薄くなって消える
            Vector4 color = color_;
            color.w *= (std::clamp)((1.0f - u) / 0.35f, 0.0f, 1.0f);
            if (auto* text = FindComponent<UITextComponent>(owner)) text->SetColor(color);
        }

        float lifetime_ = 0.9f;
        float rise_ = 46.0f;
        Vector4 normalColor_{ 1.0f, 1.0f, 1.0f, 1.0f };
        Vector4 strongColor_{ 1.0f, 0.65f, 0.2f, 1.0f };
        float stackStep_ = 26.0f;       // 連続ヒットで 1 段ごとに上へずらす量 (ピクセル)
        float stackJitter_ = 22.0f;     // 連続ヒットで左右にぶらす最大の量 (ピクセル)

        Vector3 world_{};
        uint32_t cameraId_ = 0;
        Vector4 color_{ 1.0f, 1.0f, 1.0f, 1.0f };
        float time_ = 0.0f;
        float jitter_ = 0.0f;
        float stackOffset_ = 0.0f;
        bool ready_ = false;
    };

} // namespace EGGEngine
