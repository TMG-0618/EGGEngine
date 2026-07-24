#include "RailCameraController.h"
#ifdef _DEBUG

#include"externals/imgui/imgui.h"

#endif
namespace EGGEngine {

	void RailCameraController::Initialize(Vector3 worldPos, Vector3 rotateRadian) {

		worldTransform_.translate_ = worldPos;
		worldTransform_.rotate_ = rotateRadian;
		camera_.farZ = 2000.0f;
		camera_.Initialize();

	}

	void RailCameraController::Update() {
		//worldTransform_.translate_.z -= 0.2f;
		worldTransform_.rotate_.y += 0.001f;

		worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);

		camera_.viewMatrix = Matrix4x4::Inverse(worldTransform_.matWorld_);


#ifdef _DEBUG
		ImGui::Begin("Camera");

		ImGui::SliderFloat3("railCameraTranslate", &worldTransform_.translate_.x, -100.0f, 100.0f);
		ImGui::SliderFloat3("railCameraRotate", &worldTransform_.rotate_.x, -3.14f, 3.14f);

		ImGui::End();

#endif

	}
}