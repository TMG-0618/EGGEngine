#include "TRScene.h"
#include"SceneManager.h"
using namespace EGGEngine;

TRScene::~TRScene() {

	delete camera_;
	delete debugCamera_;

}

void TRScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

}

void TRScene::Update() {

#ifdef _DEBUG
	if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F2)) {
		SceneManager::GetInstance()->RequestChange(SceneID::Game);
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

#ifdef USE_IMGUI
	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();
#endif

#endif

}

void TRScene::Draw() {



}

void TRScene::DrawImGui() {
}

void TRScene::Finalize() {}