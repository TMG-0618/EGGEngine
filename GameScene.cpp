#include "GameScene.h"
using namespace EGGEngine;

GameScene::GameScene() { Initialize(); }

GameScene::~GameScene() {
	delete camera_;
	delete model_;
}

void GameScene::Initialize() {
	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f, 0.0f, -10.0f };
	camera_->visionValue = 1.0f; // 正常視力

	model_ = new Model();
	model_->CreateObject("multiMesh.obj");

	worldTransform_.Initialize();
	worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	worldTransform_.rotate_ = { 0.0f, 3.14f, 0.0f };
	worldTransform_.translate_ = { 0.0f, 0.0f, 0.0f };
	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
	worldTransform_.TransferMatrix();

	light_.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	light_.direction = { 0.0f, -1.0f, 0.0f };
	light_.intensity = 1.0f;

}

void GameScene::Update() {
	if (Input::GetInstance()->IsKeyDown(DIK_LEFT)) { camera_->translate.x -= 0.1f; }
	if (Input::GetInstance()->IsKeyDown(DIK_RIGHT)) { camera_->translate.x += 0.1f; }
	if (Input::GetInstance()->IsKeyDown(DIK_UP)) { camera_->translate.z += 0.1f; }
	if (Input::GetInstance()->IsKeyDown(DIK_DOWN)) { camera_->translate.z -= 0.1f; }


	if (Input::GetInstance()->GetMouseWheelDelta() > 0) {
		camera_->translate.z += 0.5f; // ホイールアップでズームイン
	} else if (Input::GetInstance()->GetMouseWheelDelta() < 0) {
		camera_->translate.z -= 0.5f; // ホイールダウンでズームアウト
	}


	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
	worldTransform_.TransferMatrix();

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

	ImGui::Begin("Object");

	ImGui::SliderAngle("Rotate Y", &worldTransform_.rotate_.y, -180.0f, 180.0f);

	ImGui::End();

#endif


}

void GameScene::Draw() {
	model_->Draw(worldTransform_, *camera_, light_);
}

void GameScene::Finalize() {}