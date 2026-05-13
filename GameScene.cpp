#include "GameScene.h"   // 通常は別ファイルにするが例示のため同一ファイルに記述

void GameScene::Initialize(MyEngine* engine) {
	engine_ = engine;

	// カメラ初期化
	float aspect = static_cast<float>(engine_->GetWindow()->GetWidth())
		/ static_cast<float>(engine_->GetWindow()->GetHeight());
	camera_.Initialize(aspect);
	camera_.translate = { 0.0f, 0.0f, -10.0f };

	// モデル読み込み
	model_.CreateObject(engine_->GetDXCommon(), "resources", "multiMesh.obj");

	// トランスフォーム初期値
	transform_.scale = { 1.0f, 1.0f, 1.0f };
	transform_.rotate = { 0.0f, 0.0f, 0.0f };
	transform_.translate = { 0.0f, 0.0f, 0.0f };

	// 光源初期値
	light_.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	light_.direction = { 0.0f, -1.0f, 0.0f };
	light_.intensity = 1.0f;
}

void GameScene::Update() {
	Input* input = engine_->GetInput();

	// ─ カメラ操作の例 (別途 CameraController クラスに分けることを推奨) ─
	if (input->IsKeyDown(DIK_LEFT)) { camera_.translate.x -= 0.1f; }
	if (input->IsKeyDown(DIK_RIGHT)) { camera_.translate.x += 0.1f; }
	if (input->IsKeyDown(DIK_UP)) { camera_.translate.z += 0.1f; }
	if (input->IsKeyDown(DIK_DOWN)) { camera_.translate.z -= 0.1f; }

	// ─ モデル回転の例 ─
	transform_.rotate.y += 0.01f;

	// 行列更新 (毎フレーム必須)
	camera_.UpdateMatrix();

#ifdef USE_IMGUI
	ImGui::Begin("Camera");
	ImGui::DragFloat3("Rotate", &camera_.rotate.x, 0.01f);
	ImGui::DragFloat3("Translate", &camera_.translate.x, 0.01f);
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
	DirectXCommon* dxCommon = engine_->GetDXCommon();

	Model::PreDraw(dxCommon);
	model_.Draw(transform_, camera_, light_);
	Model::PostDraw();
}

void GameScene::Finalize() {
	// 明示的な解放が必要なものがあればここで
}