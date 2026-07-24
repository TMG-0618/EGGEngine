#include "GameScene.h"
#include"SceneManager.h"
using namespace EGGEngine;

GameScene::~GameScene() {
	delete modelPlayer_;
	delete modelPlayerBullet_;
	delete modelEnemy_;
	delete modelEnemyBullet_;
	delete modelSkydome_;
	delete modelGround_;
}

void GameScene::Initialize() {

	camera_ = std::make_unique<Camera>();
	camera_->farZ = 1000.0f;
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-50.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	railCameraController_ = std::make_unique<RailCameraController>();
	railCameraController_->Initialize(camera_->translate,camera_->rotate);


	modelPlayer_ = Model::CreateFromOBJ("railShootingPlayer.obj", "resources/railShooting");
	modelPlayerBullet_ = Model::CreateFromOBJ("railShootingPlayerBullet.obj", "resources/railShooting");
	player_ = std::make_unique<Player>();
	Vector3 playerPosition(0, 0, 50.0f);
	player_->Initialize(modelPlayer_, modelPlayerBullet_,playerPosition);

	//自キャラとレールカメラの親子関係を結ぶ
	player_->SetParent(&railCameraController_->GetWorldTransform());

	modelEnemy_ = Model::CreateFromOBJ("railShootingEnemy.obj", "resources/railShooting");
	modelEnemyBullet_ = Model::CreateFromOBJ("railShootingEnemyBullet.obj", "resources/railShooting");
	enemy_ = std::make_unique<Enemy>();
	enemy_->Initialize(modelEnemy_, modelEnemyBullet_);
	enemy_->SetPlayer(player_.get());

	modelSkydome_ = Model::CreateFromOBJ("skydome.obj");
	skydome_ = std::make_unique<Skydome>();
	skydome_->Initialize(modelSkydome_);

	modelGround_ = Model::CreateFromOBJ("railShootingGround.obj", "resources/railShooting");
	ground_ = std::make_unique<Ground>();
	ground_->Initialize(modelGround_);

	AxisIndicator::GetInstance()->SetVisible(true);
	AxisIndicator::GetInstance()->SetTargetCamera(camera_.get());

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
		railCameraController_->Update();
		camera_->viewMatrix = railCameraController_->GetCamera().GetViewMatrix();
		camera_->projectionMatrix = railCameraController_->GetCamera().GetProjectionMatrix();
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

	skydome_->Update();
	ground_->Update();

	CheckAllCollision();
}

void GameScene::Draw() {

	skydome_->Draw(*camera_.get());

	ground_->Draw(*camera_.get());
	player_->Draw(*camera_.get());
	if (enemy_) {
		enemy_->Draw(*camera_.get());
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