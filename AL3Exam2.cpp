#include "AL3Exam2.h"

using namespace EGGEngine;

AL3Exam2::~AL3Exam2() {
	delete model_;
}

void AL3Exam2::Initialize() {

	camera_ = std::make_unique<Camera>();
	camera_->Initialize();

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();
#ifdef _DEBUG
	Editor::GetInstance()->SetGameViewCamera(camera_.get());
#endif
	light_ = std::make_unique<Light>();
	light_->Initialize();
	lightDirection_ = { 0.0f,-1.0f,0.0f };
	lightColor_ = { 1.0f,1.0f,1.0f,1.0f };
	lightIntensity_ = 1.0f;
	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);
	light_->SetLightingMode(lightingMode_);

	model_ = Model::CreateFromOBJ("plane.obj");

	worldTransform_.Initialize();

	tileMap_ = TileMap::GetInstance();
	tileMap_->SetTile(0, 0, 0);

	textureHandlePlayer_ = TextureManager::Load("resources/uvChecker.png"); // 好きなテクスチャで
	player_.Initialize(tileMap_, textureHandlePlayer_, { 2.0f, 4.0f, 0.0f });
}

void AL3Exam2::Update() {

	if (Input::GetInstance()->IsKeyTriggered(DIK_0)) {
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

	player_.Update(-9.8f / 60.0f);

	worldTransform_.TransferMatrix();
}

void AL3Exam2::Draw() {
	tileMap_->Draw(*camera_, *light_);

	player_.Draw(*camera_, *light_);

	model_->Draw(worldTransform_,*camera_, *light_); 
}



void AL3Exam2::DrawImGui() {

	ImGui::Begin("Light");

	ImGui::DragFloat3("Direction", &lightDirection_.x, 0.01f, -1.0f, 1.0f);
	ImGui::ColorEdit4("Color", &lightColor_.x);
	ImGui::DragFloat("Intensity", &lightIntensity_, 0.01f, 0.0f, 10.0f);

	// LightingMode
	static const char* lightingModeItems[] =
	{
		"Lambert",
		"Half Lambert",
		"None"
	};

	int lightingMode = static_cast<int>(lightingMode_);
	if (ImGui::Combo("Lighting Mode",
		&lightingMode,
		lightingModeItems,
		IM_ARRAYSIZE(lightingModeItems)))
	{
		lightingMode_ = static_cast<EGGEngine::LightingMode>(lightingMode);
	}

	ImGui::End();

	lightDirection_ = Vector3::Normalize(lightDirection_);

	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);
	light_->SetLightingMode(lightingMode_);

	player_.DrawImGui();

}

void AL3Exam2::Finalize() {

}

