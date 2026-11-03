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

        // ---- シーンのビュー右上の軸 (Blender と同じ) から動かす ----
        /// <summary>axis (0:+X 1:+Y 2:+Z 3:-X 4:-Y 5:-Z) の方から、今の注視点を見る</summary>
        void ViewAlong(int axis);
        /// <summary>注視点を中心に回す (マウスの動いた量)</summary>
        void ViewOrbit(float deltaX, float deltaY);
        /// <summary>今見えている絵 (ビュー行列) と同じ位置・向きにする (使い始めに今の視点を引き継ぐ)</summary>
        void SetFromViewMatrix(const Matrix4x4& view);
        /// <summary>このカメラでシーンを見ているか (DataScene は F1 で切り替える)</summary>
        void SetActive(bool active) { active_ = active; }
        bool IsActive() const { return active_; }
        /// <summary>このカメラに切り替えてほしい (軸を触ったとき)</summary>
        void RequestActivate() { activateRequested_ = true; }
        bool TakeActivateRequest() { const bool r = activateRequested_; activateRequested_ = false; return r; }

    private:
        void UpdateDefault();
        void UpdateBlender();
        /// <summary>translation_ / matRot_ から Camera の行列を作る</summary>
        void ApplyMatrices();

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
        bool active_ = true;
        bool activateRequested_ = false;
    };

} // namespace EGGEngine