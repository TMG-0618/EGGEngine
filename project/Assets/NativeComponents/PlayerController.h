#pragma once
#pragma once
#include <cmath>
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Input/Input.h"

namespace EGGEngine {

    // ============================================================
    // PlayerController : キーボード / ゲームパッド左スティックで移動する
    //   moveOnXZ = false : XY 平面(横スクロール / TileMap 向け)  上=+Y
    //   moveOnXZ = true  : XZ 平面(地面の上を歩く見下ろし向け)    上=+Z
    // ============================================================
    class PlayerController : public Component {
    public:
        void Update(float dt) override {
            Input* in = Input::GetInstance();

            float x = 0.0f;   // 右 = +
            float y = 0.0f;   // 奥/上 = +
            if (in->IsKeyDown(keyLeft_))  x -= 1.0f;
            if (in->IsKeyDown(keyRight_)) x += 1.0f;
            if (in->IsKeyDown(keyUp_))    y += 1.0f;
            if (in->IsKeyDown(keyDown_))  y -= 1.0f;

            // スティックは生値なのでデッドゾーンを付ける
            if (useGamePad_ && in->IsGamePadConnected()) {
                const float sx = in->GetLeftStickX();
                const float sy = in->GetLeftStickY();
                if (std::fabs(sx) > kDeadZone) x += sx;
                if (std::fabs(sy) > kDeadZone) y += sy;
            }

            // 斜めが速くならないよう、長さを1以内に収める
            const float len = std::sqrt(x * x + y * y);
            if (len < 1e-5f) return;
            if (len > 1.0f) { x /= len; y /= len; }

            const Vector3 dir = moveOnXZ_ ? Vector3{ x, 0.0f, y } : Vector3{ x, y, 0.0f };
            owner.Translate(dir * (moveSpeed_ * dt));
        }

        void Reflect(PropertyVisitor& v) override {
            v.Float("moveSpeed", moveSpeed_, 0.1f);
            v.Bool("moveOnXZ", moveOnXZ_);
            v.Bool("useGamePad", useGamePad_);
            v.Key("keyUp", keyUp_);
            v.Key("keyDown", keyDown_);
            v.Key("keyLeft", keyLeft_);
            v.Key("keyRight", keyRight_);
        }

    private:
        static constexpr float kDeadZone = 0.2f;

        float moveSpeed_ = 5.0f;      // 1秒あたりの移動量(ワールド単位)
        bool  moveOnXZ_ = false;
        bool  useGamePad_ = true;
        uint8_t keyUp_ = DIK_W;
        uint8_t keyDown_ = DIK_S;
        uint8_t keyLeft_ = DIK_A;
        uint8_t keyRight_ = DIK_D;
    };

} // namespace EGGEngine