#include "DebugCamera.h"
#include "EGGEngine/Input/Input.h"
#include"EGGEngine/Editor/Editor.h"

namespace EGGEngine {

    void DebugCamera::Initialize() {
        matRot_ = Matrix4x4::MakeIdentity();
        camera_.fovY = 0.45f;
        camera_.aspectRatio = 16.0f / 9.0f;
        camera_.nearZ = 0.1f;
        camera_.farZ = 2000.0f;
        camera_.Initialize();
    }

    void DebugCamera::Update() {
#ifdef _DEBUG
        if (!Editor::GetInstance()->IsGameViewActive())
            return; // Game Viewにマウスが乗っていない/フォーカスされてない時は動かさない

        if (!Editor::GetInstance()->IsCameraControlEnabled())
            return;
#endif

        if (Input::GetInstance()->IsMouseButtonDown(Input::MouseButton::Left)) {
            const float speed = 0.005f;

            Vector3 forward = Matrix4x4::Transform({ 0, 0, distance_ }, matRot_);
            Vector3 pivot = Vector3::Add(translation_, forward);

            Matrix4x4 matRotDelta = Matrix4x4::Multiply(
                Matrix4x4::MakeRotateXMatrix(Input::GetInstance()->GetMouseDeltaY() * speed),
                Matrix4x4::MakeRotateYMatrix(Input::GetInstance()->GetMouseDeltaX() * speed)
            );
            matRot_ = Matrix4x4::Multiply(matRotDelta, matRot_);

            Vector3 newForward = Matrix4x4::Transform({ 0, 0, distance_ }, matRot_);
            translation_ = Vector3::Subtract(pivot, newForward);
        }

        if (Input::GetInstance()->IsMouseButtonDown(Input::MouseButton::Wheel)) {
            const float speed = 0.01f;
            Vector3 move = { -Input::GetInstance()->GetMouseDeltaX() * speed,
                              Input::GetInstance()->GetMouseDeltaY() * speed, 0 };
            move = Matrix4x4::Transform(move, matRot_);
            translation_ = Vector3::Add(translation_, move);
        }

        if (Input::GetInstance()->GetMouseWheelDelta() != 0) {
            const float speed = 0.02f;
            Vector3 move = { 0, 0, Input::GetInstance()->GetMouseWheelDelta() * speed };
            move = Matrix4x4::Transform(move, matRot_);
            translation_ = Vector3::Add(translation_, move);
        }

        // ワールド行列からビュー行列を計算してCameraに書き込む
        Matrix4x4 matTranslation = Matrix4x4::MakeTranslateMatrix(translation_);
        Matrix4x4 worldMatrix = Matrix4x4::Multiply(matRot_, matTranslation);
        camera_.viewMatrix = Matrix4x4::Inverse(worldMatrix);
        camera_.projectionMatrix = Matrix4x4::MakePerspectiveFovMatrix(
            camera_.fovY, camera_.aspectRatio, camera_.nearZ, camera_.farZ);
        camera_.viewProjectionMatrix = Matrix4x4::Multiply(
            camera_.viewMatrix, camera_.projectionMatrix);
    }

    void DebugCamera::MovePosition(const Vector2& delta)
    {
        translation_.x += delta.x;
        translation_.y += delta.y;
    }

} // namespace EGGEngine