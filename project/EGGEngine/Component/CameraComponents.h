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
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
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
        void Reflect(PropertyVisitor& v) override;

        int   GetCameraIndex() const { return cameraIndex_; }
        bool  IsStartingCamera() const { return isStarting_; }
        float GetFovRadians() const { return (fovOverride_ > 0.0f ? fovOverride_ : fovDegrees_) * kDegToRad; }
        float GetFovDegrees() const { return fovDegrees_; }
        // Play 中に画角を一時的に変える (CameraRig・CameraArea が使う)。0 以下で元に戻す
        void SetFovOverride(float degrees) { fovOverride_ = degrees; }
        float GetNearZ() const { return nearZ_; }
        float GetFarZ() const { return farZ_; }
        // カメラの正面を画面のどこに映すか(0〜1、左上が 0,0)。Camera::screenCenter と同じ
        Vector2 GetScreenCenter() const { return { screenCenterX_, screenCenterY_ }; }

    private:
        int   cameraIndex_ = 0;
        bool  isStarting_ = false;
        float fovDegrees_ = 26.0f;      // 既定カメラ(0.45rad)に近い値
        float nearZ_ = 0.1f;
        float farZ_ = 1000.0f;
        float screenCenterX_ = 0.5f;
        float screenCenterY_ = 0.5f;
        float fovOverride_ = 0.0f;      // 実行時だけ (保存しない)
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

        void SetEnabled(bool enabled) { enabled_ = enabled; }

        void LateUpdate(float dt) override;

        void Reflect(PropertyVisitor& v) override;

    private:
        // 角度の差を -180〜180 に収める(359度→1度 のような境目で逆回りしないように)
        static float DeltaAngle(float from, float to);

        uint32_t targetId_ = 0;
        Vector3 offset_{ 0.0f, 5.0f, -10.0f };
        float delay_ = 0.2f;
        bool lookAtTarget_ = false;
        Vector3 lookAtOffset_{ 0.0f, 0.0f, 0.0f };

        bool snap_ = true;              // 実行時の状態
        bool enabled_ = true;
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
