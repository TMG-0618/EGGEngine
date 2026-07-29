#include "TRScene.h"
#include<format>
using namespace EGGEngine;

TRScene::~TRScene() {

	delete camera_;
	delete debugCamera_;
	delete tetrahedron_;
}

void TRScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	tetrahedron_ = new Tetrahedron();
	tetrahedron_->Initialize();
	tetraWorldTransform_.Initialize();

}

void TRScene::Update() {

#ifdef _DEBUG
	if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F2)) {
		SceneManager::GetInstance()->RequestChange(SceneID::Game);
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

void TRScene::Draw() {

	tetrahedron_->Draw(tetraWorldTransform_, *camera_, light_);

}

void TRScene::DrawImGui() {
#ifdef USE_IMGUI



	ImGui::Begin("Inspector");

	ImGui::DragFloat3(
		"Position",
		&tetraWorldTransform_.translate_.x,
		0.1f);

	ImGui::DragFloat3(
		"Rotation",
		&tetraWorldTransform_.rotate_.x,
		0.01f);

	ImGui::DragFloat3(
		"Scale",
		&tetraWorldTransform_.scale_.x,
		0.01f);

	ImGui::End();

#endif
}

void TRScene::Finalize() {}