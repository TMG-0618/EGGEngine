#include "TRScene.h"
#include<format>
using namespace EGGEngine;

TRScene::~TRScene() {

	delete camera_;
	delete debugCamera_;
	delete model_;
}

void TRScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	light_ = std::make_unique<Light>();
	light_->Initialize();
	light_->SetDirection({ 0.0f,-1.0f,0.0f });
	light_->SetLightingMode(LightingMode::kHalfLambert);

	worldTransforDemoPlayer_.Initialize();
	worldTransforDemoPlayer_.rotate_ = { 0.0f,-3.14f,0.0f };
	textureHandle_ = TextureManager::Load("resources/demoPlayer.png");

	model_ = Model::Create();

	demoPlayer_ = std::make_unique<TRDemoPlayer>();
	demoPlayer_->Initialize("resources/Character/DemoCharacter.json");

}

void TRScene::Update(float time) {
	time;
#ifdef _DEBUG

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

	worldTransforDemoPlayer_.TransferMatrix();

	demoPlayer_->Update();

}

void TRScene::Draw() {

	//model_->Draw(worldTransforDemoPlayer_, *camera_, textureHandle_, *light_);

	demoPlayer_->Draw(*camera_, *light_);

	demoPlayer_->DrawHitboxDebug(*camera_, *light_);
}

void TRScene::DrawImGui() {
#ifdef USE_IMGUI

	ImGui::Begin("ヒットボックス描画 on/off");
	if (ImGui::Button(demoPlayer_->IsHitboxDebugEnabled() ? "ヒットボックス非表示" : "ヒットボックス表示"))
	{
		demoPlayer_->ToggleHitboxDebug();
	}
	ImGui::End();

#endif
}

void TRScene::Finalize() {}