#include "GameScene.h"
#include"SceneManager.h"
using namespace EGGEngine;

GameScene::~GameScene() {

	delete camera_;
	delete tetra_;
	delete debugCamera_;

}

void GameScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	tetra_ = new Tetrahedron();
	tetra_->Initialize();
	tetra_->SetColor(Vector4(0.2f, 0.8f, 0.8f, 1.0f));

	tetraWorldTransform_.Initialize();

}

void GameScene::Update() {

#ifdef _DEBUG

	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		debugCameraActive_ = !debugCameraActive_;
	}

	if (debugCameraActive_) {
		debugCamera_->Update();
		camera_->viewMatrix = debugCamera_->GetViewMatrix();
		camera_->projectionMatrix = debugCamera_->GetProjectionMatrix();
		camera_->TransferMatrix();

	} else {
		camera_->UpdateMatrix();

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

	tetraWorldTransform_.TransferMatrix();

}

void GameScene::Draw() {

	tetra_->Draw(tetraWorldTransform_, *camera_, light_);

}

void GameScene::Finalize() {}