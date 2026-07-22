#include "GameScene.h"
#include"SceneManager.h"
using namespace EGGEngine;

GameScene::~GameScene() {

	delete camera_;
	delete debugCamera_;
	delete modelPlayer_;
	delete player_;
	delete modelEnemy_;
	delete enemy_;
}

void GameScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-50.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();


	modelPlayer_ = Model::Create();
	playerTextureHandle_ = TextureManager::Load("resources/MHbrk.jpg");
	player_ = new Player();
	player_->Initialize(modelPlayer_, playerTextureHandle_);

	modelEnemy_ = Model::Create();
	enemyTextureHandle_ = TextureManager::Load("resources/uvChecker.png");
	enemy_ = new Enemy();
	enemy_->Initialize(modelEnemy_, enemyTextureHandle_);
	enemy_->SetPlayer(player_);

	AxisIndicator::GetInstance()->SetVisible(true);
	AxisIndicator::GetInstance()->SetTargetCamera(camera_);

}

void GameScene::Update() {

#ifdef _DEBUG

	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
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

#ifdef USE_IMGUI
	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();
#endif

#endif


	player_->Update();

	if (enemy_) {
		enemy_->Update();
	}

	CheckAllCollision();
}

void GameScene::Draw() {

	player_->Draw(*camera_);

	if (enemy_) {
		enemy_->Draw(*camera_);
	}
}

void GameScene::Finalize() {}

void GameScene::CheckAllCollision() {

	Vector3 posA, posB;

	const std::list<PlayerBullet*>& playerBullets = player_->GetBullets();
	const std::list<EnemyBullet*>& enemyBullets = enemy_->GetBullets();

#pragma region

	posA = player_->GetWorldPosition();

	for (EnemyBullet* bullet : enemyBullets) {

		posB = bullet->GetWorldPosition();

		float length = Vector3::Length(posA - posB);

		if (length <= player_->GetCollisionRadius() + bullet->GetCollisionRadius()) {

			player_->OnCollision();
			bullet->OnCollision();

		}

	}

#pragma endregion

#pragma region

	posA = enemy_->GetWorldPosition();

	for (PlayerBullet* bullet : playerBullets) {

		posB = bullet->GetWorldPosition();

		float length = Vector3::Length(posA - posB);

		if (length <= player_->GetCollisionRadius() + bullet->GetCollisionRadius()) {

			player_->OnCollision();
			bullet->OnCollision();

		}

	}

#pragma endregion

#pragma region
	for (PlayerBullet* playerBullet : playerBullets) {
		posA = playerBullet->GetWorldPosition();

		for (EnemyBullet* enemyBullet : enemyBullets) {

			posB = enemyBullet->GetWorldPosition();

			float length = Vector3::Length(posA - posB);

			if (length <= playerBullet->GetCollisionRadius() + enemyBullet->GetCollisionRadius()) {

				playerBullet->OnCollision();
				enemyBullet->OnCollision();

			}

		}
	}

#pragma endregion

}