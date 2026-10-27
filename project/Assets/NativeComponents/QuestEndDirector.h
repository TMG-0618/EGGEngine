#pragma once

#include <algorithm>
#include <cmath>

#include "EGGEngine/Component/CameraComponents.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/SceneManager/SceneTransition.h"

namespace EGGEngine {

    // AL3ActionXY2Dのクエスト終了演出。カメラオブジェクトに付ける。
    class QuestEndDirector final : public Component {
    public:
        void Start() override {
            ending_ = false;
            victory_ = false;
            elapsed_ = 0.0f;
            owner.WithId(failedTextId_).SetActive(false);
            for (Component* c : siblings) {
                if (auto* follow = dynamic_cast<FollowCamera*>(c)) follow->SetEnabled(true);
            }
        }

        void OnEvent(const std::string& event, GameObject sender) override {
            if (ending_) return;
            if (event == "Monster.Defeated" && sender.GetId() == bossId_) {
                Begin(true, sender);
            } else if (event == "Player.Defeated" && sender.GetId() == playerId_) {
                Begin(false, sender);
            }
        }

        void Update(float dt) override {
            if (!ending_) return;
            elapsed_ += (std::max)(0.0f, dt);

            const GameObject focus = owner.WithId(focusId_);
            if (focus.IsValid()) {
                const Vector3 center = focus.GetWorldPosition() + Vector3{ 0.0f, 0.7f, 0.0f };
                const float t = (std::min)(elapsed_ / kLookDuration, 1.0f);
                // 初速を抑え、時間とともに回転速度がゼロへ落ちる角度カーブ。
                const float orbit = kInitialAngularSpeed * kLookDuration * (t - 0.5f * t * t);
                const float pullBack = Smooth01(t);
                const float radius = orbitRadius_ + kPullBackRadius * pullBack;
                const float height = orbitHeight_ + kPullBackHeight * pullBack;
                const Vector3 cameraPosition{
                    center.x + std::cos(orbit) * radius,
                    center.y + height,
                    center.z + std::sin(orbit) * radius
                };
                owner.SetWorldPosition(cameraPosition);
                const float dx = center.x - cameraPosition.x;
                const float dy = center.y - cameraPosition.y;
                const float dz = center.z - cameraPosition.z;
                const float horizontal = std::sqrt(dx * dx + dz * dz);
                owner.SetRotation(Vector3{
                    -std::atan2(dy, horizontal) * kRadToDeg,
                    std::atan2(dx, dz) * kRadToDeg,
                    0.0f
                });
            }

            if (victory_) {
                if (elapsed_ >= kLookDuration) {
                    SceneManager::GetInstance()->RequestChangeWithTransition(SceneID::Data, clearTransition_, "resources/scenes/Result.scene.json");
                    ending_ = false;
                }
                return;
            }

            if (elapsed_ >= kLookDuration) owner.WithId(failedTextId_).SetActive(true);
            if (elapsed_ >= kLookDuration + kFailedMessageDuration) {
                SceneManager::GetInstance()->RequestChangeWithTransition(SceneID::Data, failTransition_, "resources/scenes/Title.scene.json");
                ending_ = false;
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.ObjectRef("player", playerId_);
            v.ObjectRef("boss", bossId_);
            v.ObjectRef("failedText", failedTextId_);
            v.Float("orbitRadius", orbitRadius_, 0.1f);
            v.Float("orbitHeight", orbitHeight_, 0.1f);
            // シーン遷移 (resources/transitions の名前。"None" = すぐ切り替える)
            v.Choice("clearTransition", clearTransition_, TransitionNames());
            v.Choice("failTransition", failTransition_, TransitionNames());
        }

    private:
        void Begin(bool victory, GameObject focus) {
            ending_ = true;
            victory_ = victory;
            elapsed_ = 0.0f;
            focusId_ = focus.GetId();
            for (Component* c : siblings) {
                if (auto* follow = dynamic_cast<FollowCamera*>(c)) follow->SetEnabled(false);
            }
            if (!victory_) owner.WithId(failedTextId_).SetActive(false);
            Raise(victory_ ? "Quest.Clear" : "Quest.Failed");    // QuestTimer はクリアでかかった時間を残す
            Raise("Quest.End");
        }

        static constexpr float kRadToDeg = 57.2957795131f;
        static constexpr float kLookDuration = 2.0f;
        static constexpr float kInitialAngularSpeed = 1.57079632679f; // 90度/秒から停止
        static constexpr float kPullBackRadius = 2.5f;
        static constexpr float kPullBackHeight = 1.8f;
        static constexpr float kFailedMessageDuration = 1.4f;

        static std::vector<std::string> TransitionNames() {
            std::vector<std::string> names{ "None" };
            for (const auto& name : SceneTransition::GetNames()) names.push_back(name);
            return names;
        }

        std::string clearTransition_ = "Blinds";    // クリア → リザルト
        std::string failTransition_ = "Blinds";     // 失敗 → タイトル
        uint32_t playerId_ = 0;
        uint32_t bossId_ = 0;
        uint32_t failedTextId_ = 0;
        uint32_t focusId_ = 0;
        float orbitRadius_ = 5.5f;
        float orbitHeight_ = 7.0f;
        float elapsed_ = 0.0f;
        bool ending_ = false;
        bool victory_ = false;

        static float Smooth01(float t) {
            t = (std::max)(0.0f, (std::min)(t, 1.0f));
            return t * t * (3.0f - 2.0f * t);
        }
    };

} // namespace EGGEngine
