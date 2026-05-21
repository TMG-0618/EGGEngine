#include "GameScene.h"
using namespace EGGEngine;

bool debugCameraActive = false;

GameScene::GameScene() { Initialize(); }

GameScene::~GameScene() {
	delete camera_;
	delete model_;
	delete debugCamera_;
	delete triangle_;
}

void GameScene::Initialize() {
	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f, 0.0f, -10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();


	model_ = new Model();
	model_->CreateObject("multiMesh.obj");

	triangle_ = new Triangle();
	triangle_->Initialize();

	triangleP0_ = { -0.5f, -0.5f, -1.0f };
	triangleP1_ = { 0.0f, 0.5f, -1.0f };
	triangleP2_ = { 0.5f, -0.5f, -1.0f };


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

	Audio::GetInstance()->SoundLoadWave("resources/se_suc03.wav", "suc03");

}

void GameScene::Update() {


	if (Input::GetInstance()->IsMouseButtonTriggered(Input::MouseButton::Left)) {

		Audio::GetInstance()->SoundPlayWave("suc03");
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		debugCameraActive = !debugCameraActive;
	}


	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
	worldTransform_.TransferMatrix();

	if (debugCameraActive) {
		debugCamera_->Update();
		camera_->viewMatrix = debugCamera_->GetViewMatrix();
		camera_->projectionMatrix = debugCamera_->GetProjectionMatrix();
		camera_->TransferMatrix();

	} else {
		camera_->UpdateMatrix();

	}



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

	ImGui::Begin("Triangle debug");

	ImGui::DragFloat3("P0", &triangleP0_.x, 0.01f);
	ImGui::DragFloat3("P1", &triangleP1_.x, 0.01f);
	ImGui::DragFloat3("P2", &triangleP2_.x, 0.01f);

	ImGui::End();

#endif
}

void GameScene::Draw() {

	model_->Draw(worldTransform_, *camera_, light_);

	triangle_->Draw(
		triangleP0_,
		triangleP1_,
		triangleP2_,
		*camera_, light_);
}

void GameScene::Finalize() {}