#include "CG2ExamScene.h"
using namespace EGGEngine;

CG2ExamScene::~CG2ExamScene() {

	delete camera_;
	delete tetra_;
	delete debugCamera_;

}

void CG2ExamScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	tetra_ = new Tetrahedron();
	tetra_->Initialize();

	tetraWorldTransform_.Initialize();

}

void CG2ExamScene::Update() {

#ifdef _DEBUG

	if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}


	if (Input::GetInstance()->IsKeyTriggered(DIK_F2)) {
		SceneManager::GetInstance()->RequestChange(SceneID::Game);
	}
	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::TR);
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

void CG2ExamScene::Draw() {

	tetra_->Draw(tetraWorldTransform_, *camera_, light_);

}

void CG2ExamScene::DrawImGui() {

#ifdef USE_IMGUI
	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();
#endif
}

void CG2ExamScene::Finalize() {}