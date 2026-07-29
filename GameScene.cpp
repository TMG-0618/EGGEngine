#include "GameScene.h"
using namespace EGGEngine;

GameScene::~GameScene() {

	delete camera_;
	delete debugCamera_;
	delete modelPlayer_;
	delete player_;
}

void GameScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-50.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();


	modelPlayer_ = Model::Create();

	textureHandle_ = TextureManager::Load("resources/MHbrk.jpg");

	player_ = new Player();
	player_->Initialize(modelPlayer_,textureHandle_);

	AxisIndicator::GetInstance()->SetVisible(true);
	AxisIndicator::GetInstance()->SetTargetCamera(camera_);

}

void GameScene::Update() {

#ifdef _DEBUG

	if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::TR);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F4)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG2Exam);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_C)) {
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


	player_->Update();

}

void GameScene::Draw() {

	player_->Draw(*camera_);
}

void GameScene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();


#endif

}

void GameScene::Finalize() {}