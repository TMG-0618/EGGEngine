#include "AL3Exam2.h"

using namespace EGGEngine;

AL3Exam2::~AL3Exam2() {
	delete skydomeModel_;
}

void AL3Exam2::Initialize() {
	camera_ = std::make_unique<Camera>();
	camera_->Initialize();

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();
#ifdef _DEBUG
	Editor::GetInstance()->SetGameViewCamera(camera_.get());
	Editor::GetInstance()->SetDebugCamera(debugCamera_.get());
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

	tileMap_ = TileMap::GetInstance();
	tileMap_->SetTile(0, 0, 0);

	textureHandlePlayer_ = TextureManager::Load("resources/uvChecker.png"); // 好きなテクスチャで
	player_.Initialize(tileMap_, textureHandlePlayer_, { 2.0f, 4.0f, 0.0f });

	respawnPosition_ =
		player_.GetWorldPosition();

	cameraFollowX_ =
		player_.GetWorldPosition().x;

	camera_->translate =
	{
		cameraFollowX_,
		player_.GetWorldPosition().y,
		-30.0f
	};

	skydomeModel_ = Model::CreateFromOBJ("skyDomeNight.obj");

	skydome_ = std::make_unique<Skydome>();
	skydome_->Initialize(skydomeModel_);
	
	Audio::GetInstance()->SoundLoadWave("resources/AL3Exam2SpikeHit.wav", "Hit");
	Audio::GetInstance()->SoundLoadWave("resources/AL3Exam2BGM.wav", "BGM");
	
	Audio::GetInstance()->SoundPlayWave("BGM", true);
}

void AL3Exam2::Update()
{
#ifdef _DEBUG
	if (Input::GetInstance()->IsKeyTriggered(DIK_0)) {
		debugCameraActive_ = !debugCameraActive_;
	}
#endif
	// ========================================
	// プレイヤー更新
	// ========================================

	player_.Update(-4.9f / 60.0f);

	if (tileMap_->IsCheckpoint(
		player_.GetWorldPosition()))
	{
		respawnPosition_ =
			player_.GetWorldPosition();
	}

	if (tileMap_->IsSpike(
		player_.GetWorldPosition()))
	{
		player_.SetWorldPosition(
			respawnPosition_);

		Audio::GetInstance()->SoundPlayWave("Hit");
	}

	// ========================================
	// ゴール判定
	// ========================================

	if (tileMap_->IsGoal(
		player_.GetWorldPosition()))
	{
		Audio::GetInstance();

		SceneManager::GetInstance()->RequestChange(
			SceneID::AL3Exam2Clear);

		return;
	}

	// ========================================
	// カメラ更新
	// ========================================

	if (debugCameraActive_)
	{
		debugCamera_->Update();

		camera_->viewMatrix =
			debugCamera_->GetCamera().GetViewMatrix();

		camera_->projectionMatrix =
			debugCamera_->GetCamera().GetProjectionMatrix();

		camera_->TransferMatrix();
	} else
	{
		UpdateGameplayCamera();

		camera_->UpdateMatrix();
		camera_->TransferMatrix();
	}

	skydome_->Update();
}

void AL3Exam2::Draw() {

	skydome_->Draw(*camera_, *light_);

	tileMap_->Draw(*camera_, *light_);

	player_.Draw(*camera_, *light_);

}



void AL3Exam2::DrawImGui() {
#ifdef _DEBUG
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
#endif
}

void AL3Exam2::Finalize() {

}

void AL3Exam2::UpdateGameplayCamera()
{
	Vector3 playerPosition =
		player_.GetWorldPosition();

	Vector3 cameraPosition =
		camera_->translate;

	// ========================================
	// プレイヤーがカメラの右側へ出た
	// ========================================

	float playerRelativeX =
		playerPosition.x - cameraPosition.x;

	float targetCameraX =
		cameraPosition.x;

	if (playerRelativeX > cameraDeadZoneRight_)
	{
		targetCameraX =
			playerPosition.x - cameraDeadZoneRight_;
	}

	// ========================================
	// プレイヤーがカメラの左側へ出た
	// ========================================

	else if (playerRelativeX < -cameraDeadZoneLeft_)
	{
		targetCameraX =
			playerPosition.x + cameraDeadZoneLeft_;
	}

	// ========================================
	// イージング
	// ========================================

	const float deltaTime = 1.0f / 60.0f;

	float t =
		1.0f -
		std::exp(-cameraFollowSpeed_ * deltaTime);

	cameraFollowX_ +=
		(targetCameraX - cameraFollowX_) * t;

	camera_->translate.x =
		cameraFollowX_;

	camera_->translate.y =
		playerPosition.y;

	camera_->translate.z =
		-30.0f;
}