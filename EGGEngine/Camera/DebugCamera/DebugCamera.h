#pragma once
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

    class DebugCamera {
    public:
        /// <summary>デバッグカメラの操作方式</summary>
        enum class Mode {
            Default, // 左クリック回転、ホイールクリック平行移動、ホイール回転でズーム(視点ごと前後移動)
            Blender, // ホイールクリック回転、Shift+ホイールクリック平行移動、Ctrl+ホイールクリック/ホイール回転でズーム(注視点固定)
        };

        DebugCamera() = default;
        ~DebugCamera() = default;

        void Initialize();
        void Update();

        void MovePosition(const Vector2& delta);

        /// <summary>位置・角度・ズーム距離をInitialize()時点の状態に戻す</summary>
        void Reset();

        void SetMode(Mode mode) { mode_ = mode; }
        Mode GetMode() const { return mode_; }

        // KamataEngine版に合わせて Camera& を返す
        const Camera& GetCamera() const { return camera_; }

    private:
        void UpdateDefault();
        void UpdateBlender();

        /// <summary>現在の注視点(pivot)のワールド座標を返す</summary>
        Vector3 ComputePivot() const;

        /// <summary>注視点pivotを固定したまま、現在の回転行列(matRot_)に基づいてtranslation_を再計算する</summary>
        void RecalculateTranslationFromPivot(const Vector3& pivot);

        /// <summary>注視点を中心に回転させる(オービット)</summary>
        void Orbit(float deltaX, float deltaY);

        /// <summary>カメラの向きに対して平面上を平行移動させる(パン)</summary>
        void Pan(float deltaX, float deltaY);

        /// <summary>注視点を固定したままdistance_を変化させる(ズーム)</summary>
        void Zoom(float delta);

        Mode      mode_ = Mode::Blender;

        float     distance_ = 50.0f;
        Vector3   translation_ = { 0, 0, -50 };
        Matrix4x4 matRot_;

        // Reset()で戻す先となる、Initialize()時点の初期状態
        float     initialDistance_ = 50.0f;
        Vector3   initialTranslation_ = { 0, 0, -50 };
        Matrix4x4 initialMatRot_;

        Camera camera_;
    };

} // namespace EGGEngine