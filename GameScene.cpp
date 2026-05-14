#include "GameScene.h"   // 通常は別ファイルにするが例示のため同一ファイルに記述

using namespace EGGEngine;

GameScene::GameScene() { Initialize(); }
GameScene::~GameScene() { 

	delete camera_;
	delete model_;
}

void GameScene::Initialize() {
	
	camera_ = new EGGEngine::Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f, 0.0f, -10.0f };

	// モデル読み込み
	model_ = new EGGEngine::Model();
	model_->CreateObject("multiMesh.obj");

	// トランスフォーム初期値
	worldTransform_.Initialize();
	worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	worldTransform_.rotate_ = { 0.0f, 3.14f, 0.0f };
	worldTransform_.translate_ = { 0.0f, 0.0f, 0.0f };
	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);

	worldTransform_.TransferMatrix();

	// 光源初期値
	light_.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	light_.direction = { 0.0f, -1.0f, 0.0f };
	light_.intensity = 1.0f;
}

void GameScene::Update() {

	// ─ カメラ操作の例 (別途 CameraController クラスに分けることを推奨) ─
	if (Input::GetInstance()->IsKeyDown(DIK_LEFT)) { camera_->translate.x -= 0.1f; }
	if (Input::GetInstance()->IsKeyDown(DIK_RIGHT)) { camera_->translate.x += 0.1f; }
	if (Input::GetInstance()->IsKeyDown(DIK_UP)) { camera_->translate.z += 0.1f; }
	if (Input::GetInstance()->IsKeyDown(DIK_DOWN)) { camera_->translate.z -= 0.1f; }

	// ─ モデル回転の例 ─
	//worldTransform_.rotate_.y += 0.01f;

	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);

	worldTransform_.TransferMatrix();

	// 行列更新 (毎フレーム必須)
	camera_->UpdateMatrix();

#ifdef USE_IMGUI
	ImGui::Begin("Camera");
	ImGui::DragFloat3("Rotate", &camera_->rotate.x, 0.01f);
	ImGui::DragFloat3("Translate", &camera_->translate.x, 0.01f);
	ImGui::End();

	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();
#endif
}

void GameScene::Draw() {

	model_->Draw(worldTransform_, *camera_, light_);

}

void GameScene::Finalize() {
	// 明示的な解放が必要なものがあればここで
}