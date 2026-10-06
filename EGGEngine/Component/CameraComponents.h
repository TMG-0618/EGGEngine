#pragma once
// ============================================================
// カメラ関連コンポーネント
//   CameraComponent : このオブジェクトを「ゲーム中のカメラ」にする(カメラ番号・開始カメラ・画角)
//   FollowCamera    : 指定したオブジェクトを、オフセットと遅れつきで追いかける
//   SwitchCamera    : ゲーム中のカメラを番号で切り替える(KeyInput の target にできる)
//
//   ゲーム中(Play / Release)専用。エディタのデバッグカメラには干渉しない。
// ============================================================
#include <cmath>
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/SceneData/SceneMath.h"

namespace EGGEngine {

    // ------------------------------------------------------------
    // CameraComponent
    //   オブジェクトの位置・回転がそのままカメラの姿勢になる(拡縮は無視。親子も反映される)
    //   isStarting : Play 開始時に使うカメラ。シーン内で1つだけ(エディタが他を自動で外す)
    //   cameraIndex: カメラ番号。SwitchCamera / SetActiveCamera で指定する
    // ------------------------------------------------------------
    class CameraComponent : public Component {
    public:
        void Reflect(PropertyVisitor& v) override {
            v.Int("cameraIndex", cameraIndex_);
            v.Bool("isStarting", isStarting_);
            v.Float("fov", fovDegrees_, 0.1f);      // 度(縦方向)
            v.Float("nearZ", nearZ_, 0.01f);
            v.Float("farZ", farZ_, 1.0f);
        }

        int   GetCameraIndex() const { return cameraIndex_; }
        bool  IsStartingCamera() const { return isStarting_; }
        float GetFovRadians() const { return fovDegrees_ * kDegToRad; }
        float GetNearZ() const { return nearZ_; }
        float GetFarZ() const { return farZ_; }

    private:
        int   cameraIndex_ = 0;
        bool  isStarting_ = false;
        float fovDegrees_ = 26.0f;      // 既定カメラ(0.45rad)に近い値
        float nearZ_ = 0.1f;
        float farZ_ = 1000.0f;
    };

    // ------------------------------------------------------------
    // FollowCamera : target の位置 + offset を目指して移動する(LateUpdate で動くので、追う側の移動後に反映される)
    //   target         : 追いかけるオブジェクト(Inspector でシーン内から選ぶ)
    //   offset         : target のワールド位置からの相対位置(ワールド軸)
    //   delay          : 追従の遅れ(秒)。0 = 即座に追従。大きいほどゆっくり追いつく(約 delay 秒で 63% 到達)
    //   lookAtTarget   : true なら target の方を向く(回転を上書きする)
    //   lookAtOffset   : 注視点の補正(例: (0,1,0) で頭の高さを見る)
    //   ※ CameraComponent と同じオブジェクトに付ける。Play 開始の最初のフレームは遅れなしで合わせる
    // ------------------------------------------------------------
    class FollowCamera : public Component {
    public:
        void Start() override { snap_ = true; }

        void LateUpdate(float dt) override {
            if (targetId_ == 0) return;
            const GameObject target = owner.WithId(targetId_);
            if (!target.IsValid()) return;

            const Vector3 targetPos = target.GetWorldPosition();
            const Vector3 desired{ targetPos.x + offset_.x, targetPos.y + offset_.y, targetPos.z + offset_.z };

            // フレームレートに依存しない指数スムージング
            const float alpha = (snap_ || delay_ <= 0.0f) ? 1.0f : 1.0f - std::exp(-dt / delay_);

            const Vector3 cur = owner.GetWorldPosition();
            owner.SetWorldPosition(Vector3{
                cur.x + (desired.x - cur.x) * alpha,
                cur.y + (desired.y - cur.y) * alpha,
                cur.z + (desired.z - cur.z) * alpha });

            if (lookAtTarget_) {
                const Vector3 camPos = owner.GetWorldPosition();
                const float dx = targetPos.x + lookAtOffset_.x - camPos.x;
                const float dy = targetPos.y + lookAtOffset_.y - camPos.y;
                const float dz = targetPos.z + lookAtOffset_.z - camPos.z;
                const float horizontal = std::sqrt(dx * dx + dz * dz);
                if (horizontal > 1e-5f || std::fabs(dy) > 1e-5f) {
                    // 左手系・+Z が正面。ヨー = Y軸回り、ピッチ = X軸回り(下を向くと正)。回転順は X→Y→Z を想定
                    const float yaw = std::atan2(dx, dz) * kRadToDeg;
                    const float pitch = -std::atan2(dy, horizontal) * kRadToDeg;
                    Vector3 r = owner.GetRotation();
                    r.x += DeltaAngle(r.x, pitch) * alpha;
                    r.y += DeltaAngle(r.y, yaw) * alpha;
                    r.z = 0.0f;
                    owner.SetRotation(r);
                }
            }
            snap_ = false;
        }

        void Reflect(PropertyVisitor& v) override {
            v.ObjectRef("target", targetId_);
            v.Vec3("offset", offset_, 0.05f);
            v.Float("delay", delay_, 0.01f);
            v.Bool("lookAtTarget", lookAtTarget_);
            v.Vec3("lookAtOffset", lookAtOffset_, 0.05f);
        }

    private:
        // 角度の差を -180〜180 に収める(359度→1度 のような境目で逆回りしないように)
        static float DeltaAngle(float from, float to) {
            float d = std::fmod(to - from, 360.0f);
            if (d > 180.0f) d -= 360.0f;
            else if (d < -180.0f) d += 360.0f;
            return d;
        }

        uint32_t targetId_ = 0;
        Vector3 offset_{ 0.0f, 5.0f, -10.0f };
        float delay_ = 0.2f;
        bool lookAtTarget_ = false;
        Vector3 lookAtOffset_{ 0.0f, 0.0f, 0.0f };

        bool snap_ = true;              // 実行時の状態
    };

    // ------------------------------------------------------------
    // SwitchCamera : ゲーム中のカメラを cameraIndex のカメラに切り替える
    //   KeyInput の target にして mode = Pressed にすれば、キーを押した瞬間に切り替わる
    // ------------------------------------------------------------
    class SwitchCamera : public ActionComponent {
    public:
        void Execute(float value, float /*dt*/) override {
            if (value > 0.0f && events) events->SetActiveCamera(cameraIndex_);
        }

        void Reflect(PropertyVisitor& v) override {
            v.Int("cameraIndex", cameraIndex_);
        }

    private:
        int cameraIndex_ = 0;
    };

} // namespace EGGEngine