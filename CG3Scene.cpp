#include "CG3Scene.h"
using namespace EGGEngine;

CG3Scene::~CG3Scene() {

	delete camera_;
	delete tetra_;
	delete debugCamera_;

}

void CG3Scene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	tetra_ = new Tetrahedron();
	tetra_->Initialize();

	tetraWorldTransform_.Initialize();

}

void CG3Scene::Update() {

#ifdef _DEBUG
	if (Input::GetInstance()->IsKeyTriggered(DIK_F2)) {
		SceneManager::GetInstance()->RequestChange(SceneID::Game);
	}
	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::TR);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F4)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG2Exam);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		debugCameraActive_ = !debugCameraActive_;
	}

	if (debugCameraActive_) {
		debugCamera_->Update();
		camera_->viewMatrix = debugCamera_->GetCamera().GetViewMatrix();
		camera_->projectionMatrix = debugCamera_->GetCamera().GetProjectionMatrix();
		camera_->TransferMatrix();

	} else {
		camera_->UpdateMatrix();
		camera_->TransferMatrix();

	}



#endif

	tetraWorldTransform_.TransferMatrix();
}

void CG3Scene::Draw() {

	tetra_->Draw(tetraWorldTransform_, *camera_, light_);

}

void CG3Scene::DrawImGui() {

#ifdef USE_IMGUI
	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();
#endif
}

void CG3Scene::Finalize() {}