#include "DebugCamera.h"
#include <algorithm>
#include <cmath>
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Editor/Editor.h"

namespace EGGEngine {

    void DebugCamera::Initialize() {
        matRot_ = Matrix4x4::MakeIdentity();
        camera_.fovY = 0.45f;
        camera_.aspectRatio = 16.0f / 9.0f;
        camera_.nearZ = 0.1f;
        camera_.farZ = 2000.0f;
        camera_.Initialize();

        // Reset()で戻す先として、初期状態を保存しておく
        initialDistance_ = distance_;
        initialTranslation_ = translation_;
        initialMatRot_ = matRot_;
    }

    Vector3 DebugCamera::ComputePivot() const {
        Vector3 forward = Matrix4x4::Transform({ 0, 0, distance_ }, matRot_);
        return Vector3::Add(translation_, forward);
    }

    void DebugCamera::RecalculateTranslationFromPivot(const Vector3& pivot) {
        Vector3 newForward = Matrix4x4::Transform({ 0, 0, distance_ }, matRot_);
        translation_ = Vector3::Subtract(pivot, newForward);
    }

    void DebugCamera::Orbit(float deltaX, float deltaY) {
        const float speed = 0.005f;

        Vector3 pivot = ComputePivot();

        Matrix4x4 matRotDelta = Matrix4x4::Multiply(
            Matrix4x4::MakeRotateXMatrix(deltaY * speed),
            Matrix4x4::MakeRotateYMatrix(deltaX * speed)
        );
        matRot_ = Matrix4x4::Multiply(matRotDelta, matRot_);

        // 回転後も同じpivotを見続けるようにtranslation_を再計算
        RecalculateTranslationFromPivot(pivot);
    }

    void DebugCamera::Pan(float deltaX, float deltaY) {
        const float speed = 0.1f;

        Vector3 move = { -deltaX * speed, deltaY * speed, 0 };
        move = Matrix4x4::Transform(move, matRot_);
        translation_ = Vector3::Add(translation_, move);
    }

    void DebugCamera::Zoom(float delta) {
        const float speed = 0.2f;

        Vector3 pivot = ComputePivot();

        // distance_自体を変化させる (pivotとの距離が伸び縮みする)
        distance_ += delta * speed;

        // 距離が0以下やマイナスになると反転してしまうため下限を設ける
        constexpr float kMinDistance = 0.1f;
        if (distance_ < kMinDistance) {
            distance_ = kMinDistance;
        }

        // distance_が変わってもpivotの位置は変えない
        RecalculateTranslationFromPivot(pivot);
    }

    void DebugCamera::Update() {
#ifdef EGG_EDITOR
        if (!Editor::GetInstance()->IsGameViewActive())
            return;

        if (!Editor::GetInstance()->IsCameraControlEnabled())
            return;
#endif

        auto* input = Input::GetInstance();

        bool ctrlDownForReset =
            input->IsKeyDown(DIK_LCONTROL) || input->IsKeyDown(DIK_RCONTROL);

        if (ctrlDownForReset && input->IsKeyTriggered(DIK_R)) {
            Reset();
        }

        if (mode_ == Mode::Blender) {
            UpdateBlender();
        } else {
            UpdateDefault();
        }

        ApplyMatrices();
    }

    void DebugCamera::ApplyMatrices() {
        // ワールド行列からビュー行列を計算してCameraに書き込む
        Matrix4x4 matTranslation = Matrix4x4::MakeTranslateMatrix(translation_);
        Matrix4x4 worldMatrix = Matrix4x4::Multiply(matRot_, matTranslation);
        camera_.viewMatrix = Matrix4x4::Inverse(worldMatrix);
        camera_.projectionMatrix = Matrix4x4::MakePerspectiveFovMatrix(
            camera_.fovY, camera_.aspectRatio, camera_.nearZ, camera_.farZ);
        camera_.viewProjectionMatrix = Matrix4x4::Multiply(
            camera_.viewMatrix, camera_.projectionMatrix);
    }

    // ============================================================
    // Default モード (既存の挙動そのまま)
    // ============================================================
    void DebugCamera::UpdateDefault() {
        if (Input::GetInstance()->IsMouseButtonDown(Input::MouseButton::Left)) {
            Orbit(
                float(Input::GetInstance()->GetMouseDeltaX()),
                float(Input::GetInstance()->GetMouseDeltaY()));
        }

        if (Input::GetInstance()->IsMouseButtonDown(Input::MouseButton::Wheel)) {
            Pan(
                float(Input::GetInstance()->GetMouseDeltaX()),
                float(Input::GetInstance()->GetMouseDeltaY()));
        }

        if (Input::GetInstance()->GetMouseWheelDelta() != 0) {
            // 既存仕様: 視点ごと前後に移動する(注視点は固定されない)ズーム
            const float speed = 0.02f;
            Vector3 move = { 0, 0, Input::GetInstance()->GetMouseWheelDelta() * speed };
            move = Matrix4x4::Transform(move, matRot_);
            translation_ = Vector3::Add(translation_, move);
        }
    }

    // ============================================================
    // Blender モード
    // 中ボタン単体: 回転(オービット)
    // Shift+中ボタン: 平行移動(パン)
    // Ctrl+中ボタンドラッグ、もしくはホイール回転: ズーム(注視点固定)
    // ============================================================
    void DebugCamera::UpdateBlender() {
        auto* input = Input::GetInstance();

        bool shiftDown = input->IsKeyDown(DIK_LSHIFT) || input->IsKeyDown(DIK_RSHIFT);
        bool ctrlDown = input->IsKeyDown(DIK_LCONTROL) || input->IsKeyDown(DIK_RCONTROL);

        if (input->IsMouseButtonDown(Input::MouseButton::Wheel)) {
            float dx = float(input->GetMouseDeltaX());
            float dy = float(input->GetMouseDeltaY());

            if (ctrlDown) {
                // Ctrl+中ボタンドラッグ: 縦方向の動きをズーム量として使う
                Zoom(dy);
            } else if (shiftDown) {
                Pan(dx, dy);
            } else {
                Orbit(dx, dy);
            }
        }

        // ホイール回転によるズームは常に有効(Blenderの標準操作)
        if (input->GetMouseWheelDelta() != 0) {
            // ホイールを上に回す(正の値)ほど近づく感覚に合わせて符号を反転
            Zoom(static_cast<float>(-input->GetMouseWheelDelta()) * 0.25f);
        }
    }

    void DebugCamera::MovePosition(const Vector2& delta)
    {
        translation_.x += delta.x;
        translation_.y += delta.y;
    }

    void DebugCamera::ViewAlong(int axis) {
        static const Vector3 kAxes[6] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } };
        const Vector3 pivot = ComputePivot();
        const Vector3& from = kAxes[(axis % 6 + 6) % 6];
        // カメラの前 = from の反対。前 (0, 0, 1) を X 回転 → Y 回転した向きが (cos p sin y, -sin p, cos p cos y)
        const Vector3 forward{ -from.x, -from.y, -from.z };
        const float yaw = std::atan2(forward.x, forward.z);
        const float pitch = -std::asin((std::max)(-1.0f, (std::min)(1.0f, forward.y)));
        matRot_ = Matrix4x4::Multiply(Matrix4x4::MakeRotateXMatrix(pitch), Matrix4x4::MakeRotateYMatrix(yaw));
        RecalculateTranslationFromPivot(pivot);
        ApplyMatrices();
    }

    void DebugCamera::ViewOrbit(float deltaX, float deltaY) {
        Orbit(deltaX, deltaY);
        ApplyMatrices();
    }

    void DebugCamera::SetFromViewMatrix(const Matrix4x4& view) {
        const Matrix4x4 world = Matrix4x4::Inverse(view);
        translation_ = Vector3{ world.m[3][0], world.m[3][1], world.m[3][2] };
        matRot_ = world;
        matRot_.m[3][0] = matRot_.m[3][1] = matRot_.m[3][2] = 0.0f;
        ApplyMatrices();
    }

    void DebugCamera::Reset() {
        distance_ = initialDistance_;
        translation_ = initialTranslation_;
        matRot_ = initialMatRot_;
    }

} // namespace EGGEngine