#include "DebugCamera.h"
#include"EGGEngine/Input/Input.h"

namespace EGGEngine {

	void DebugCamera::Initialize() {
		matRot_ = Matrix4x4::MakeIdentity();
		projectionMatrix_ = Matrix4x4::MakePerspectiveFovMatrix(0.45f, 16.0f / 9.0f, 0.1f, 100.0f);

	}

    void DebugCamera::Update() {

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

        Matrix4x4 matTranslation = Matrix4x4::MakeTranslateMatrix(translation_);
        Matrix4x4 worldMatrix = Matrix4x4::Multiply(matRot_, matTranslation);
        viewMatrix_ = Matrix4x4::Inverse(worldMatrix);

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
    }
}