#include "Camera.h"

namespace EGGEngine {

	void Camera::Initialize() {
		UpdateMatrix();
	}

	void Camera::UpdateMatrix() {
		// カメラのワールド行列からビュー行列を求める
		Matrix4x4 cameraWorldMatrix = Matrix4x4::MakeAffinMatrix(
			{ 1.0f, 1.0f, 1.0f },
			rotate,
			translate);

		viewMatrix = Matrix4x4::Inverse(cameraWorldMatrix);
		projectionMatrix = Matrix4x4::MakePerspectiveFovMatrix(fovY, aspectRatio, nearZ, farZ);
		viewProjectionMatrix = Matrix4x4::Multiply(viewMatrix, projectionMatrix);
	}

	void Camera::TransferMatrix() {

		viewProjectionMatrix = Matrix4x4::Multiply(viewMatrix, projectionMatrix);

	}

}