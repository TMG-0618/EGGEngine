#include "GameScene.h"
using namespace EGGEngine;

bool debugCameraActive = false;

GameScene::GameScene() { Initialize(); }

GameScene::~GameScene() {
	delete camera_;
	delete model_;
	delete debugCamera_;
	delete triangle_;
	delete triangle2_;
	delete tetra_;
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

	triangle2_ = new Triangle();
	triangle2_->Initialize();
	triangle2_->SetColor({ 1.0f, 0.0f, 0.0f, 1.0f });

	tetra_ = new Tetrahedron();
	tetra_->Initialize();

	trianglePoint_[0] = { -0.5f,-0.5f,0.0f };
	trianglePoint_[1] = { 0.0f,0.5f,0.0f };
	trianglePoint_[2] = { 0.5f,-0.5f,0.0f };

	worldTransform_.Initialize();
	worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	worldTransform_.rotate_ = { 0.0f, 3.14f, 0.0f };
	worldTransform_.translate_ = { 0.0f, 0.0f, 0.0f };
	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
	worldTransform_.TransferMatrix();

	triangleWorldTransform_.Initialize();
	triangleWorldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	triangleWorldTransform_.translate_ = { 0.0f, 0.0f, -1.0f };
	triangleWorldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		triangleWorldTransform_.scale_, triangleWorldTransform_.rotate_, triangleWorldTransform_.translate_);
	triangleWorldTransform_.TransferMatrix();

	triangle2WorldTransform_.Initialize();
	triangle2WorldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	triangle2WorldTransform_.translate_ = { 1.0f, 1.0f, -2.0f };
	triangle2WorldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		triangle2WorldTransform_.scale_, triangle2WorldTransform_.rotate_, triangle2WorldTransform_.translate_);
	triangle2WorldTransform_.TransferMatrix();

	tetraWorldTransform_.Initialize();
	tetraWorldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	tetraWorldTransform_.translate_ = { -1.0f, 1.0f, -2.0f };
	tetraWorldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		tetraWorldTransform_.scale_, tetraWorldTransform_.rotate_, tetraWorldTransform_.translate_);
	tetraWorldTransform_.TransferMatrix();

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

	ImGui::SliderFloat3("triangle1Translate", &triangleWorldTransform_.translate_.x, -10.0f, 10.0f, "%0.2f");
	ImGui::SliderAngle("triangle1Rotate Y", &triangleWorldTransform_.rotate_.y, -180.0f, 180.0f);
	ImGui::DragFloat3("triangle1Scale", &triangleWorldTransform_.scale_.x, 0.01f, 0.1f, 10.0f);

	ImGui::Separator();

	ImGui::SliderFloat3("triangle2Translate", &triangle2WorldTransform_.translate_.x, -10.0f, 10.0f, "%0.2f");
	ImGui::SliderAngle("triangle2Rotate Y", &triangle2WorldTransform_.rotate_.y, -180.0f, 180.0f);
	ImGui::DragFloat3("triangle2Scale", &triangle2WorldTransform_.scale_.x, 0.01f, 0.1f, 10.0f);

	ImGui::End();

#endif


	worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
	worldTransform_.TransferMatrix();

	triangleWorldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		triangleWorldTransform_.scale_, triangleWorldTransform_.rotate_, triangleWorldTransform_.translate_);
	triangleWorldTransform_.TransferMatrix();

	triangle2WorldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		triangle2WorldTransform_.scale_, triangle2WorldTransform_.rotate_, triangle2WorldTransform_.translate_);
	triangle2WorldTransform_.TransferMatrix();
}

void GameScene::Draw() {

	model_->Draw(worldTransform_, *camera_, light_);

	triangle_->Draw(
		triangleWorldTransform_,
		trianglePoint_[0],
		trianglePoint_[1],
		trianglePoint_[2],
		*camera_, light_);

	triangle2_->Draw(
		triangle2WorldTransform_,
		trianglePoint_[0],
		trianglePoint_[1],
		trianglePoint_[2],
		*camera_, light_);

	tetra_->Draw(tetraWorldTransform_, *camera_, light_);
}

void GameScene::Finalize() {}