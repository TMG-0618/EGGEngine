#include "GameScene.h"
using namespace EGGEngine;

GameScene::~GameScene() {
	delete modelPlayer_;
	delete modelPlayerBullet_;
	delete modelPlayer3DReticle_;
	delete modelEnemy_;
	delete modelEnemyBullet_;
	delete modelSkydome_;
	delete modelGround_;
}

void GameScene::Initialize() {

	LoadEnemyPopData();

	camera_ = std::make_unique<Camera>();
	camera_->farZ = 1000.0f;
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-50.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	railCameraController_ = std::make_unique<RailCameraController>();
	railCameraController_->Initialize(camera_->translate, camera_->rotate);


	modelPlayer_ = Model::CreateFromOBJ("railShootingPlayer.obj", "resources/railShooting");
	modelPlayerBullet_ = Model::CreateFromOBJ("railShootingPlayerBullet.obj", "resources/railShooting");
	modelPlayer3DReticle_ = Model::CreateFromOBJ("railShootingPlayerReticle3D.obj", "resources/railShooting");

	player_ = std::make_unique<Player>();
	Vector3 playerPosition(0, 0, 50.0f);
	player_->Initialize(modelPlayer_,modelPlayerBullet_, modelPlayer3DReticle_, playerPosition);
	player_->SetGameScene(this);

	//自キャラとレールカメラの親子関係を結ぶ
	player_->SetParent(&railCameraController_->GetWorldTransform());

	modelEnemy_ = Model::CreateFromOBJ("railShootingEnemy.obj", "resources/railShooting");
	modelEnemyBullet_ = Model::CreateFromOBJ("railShootingEnemyBullet.obj", "resources/railShooting");

	modelSkydome_ = Model::CreateFromOBJ("skydome.obj");
	skydome_ = std::make_unique<Skydome>();
	skydome_->Initialize(modelSkydome_);

	modelGround_ = Model::CreateFromOBJ("railShootingGround.obj", "resources/railShooting");
	ground_ = std::make_unique<Ground>();
	ground_->Initialize(modelGround_);
	
#ifdef _DEBUG
	AxisIndicator::GetInstance()->SetVisible(true);
	AxisIndicator::GetInstance()->SetTargetCamera(camera_.get());
#endif
}

void GameScene::Update() {

#ifdef _DEBUG

	if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::TR);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_F4)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG2Exam);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_C)) {
		debugCameraActive_ = !debugCameraActive_;
	}

	if (debugCameraActive_) {
		debugCamera_->Update();
		camera_->viewMatrix = debugCamera_->GetCamera().GetViewMatrix();
		camera_->projectionMatrix = debugCamera_->GetCamera().GetProjectionMatrix();
		camera_->TransferMatrix();

	} 


#endif

	if (!debugCameraActive_) {
		railCameraController_->Update();
		camera_->viewMatrix = railCameraController_->GetCamera().GetViewMatrix();
		camera_->projectionMatrix = railCameraController_->GetCamera().GetProjectionMatrix();
		camera_->TransferMatrix();
	}

	player_->Update();

	playerBullets_.remove_if([](const auto& bullet) {
		return bullet->IsDead();
		});

	for (auto& bullet : playerBullets_) {
		bullet->Update();
	}

	UpdateEnemyPopCommands();

	enemies_.remove_if([](const auto& enemy) {

		return enemy->IsDead();
		});

	for (auto& enemy : enemies_) {
		enemy->Update();
	}

	enemyBullets_.remove_if([](const auto& enemyBullet) {
		return enemyBullet->IsDead();
	
		});

	for (auto& enemyBullet : enemyBullets_) {
		enemyBullet->Update();
	}

	skydome_->Update();
	ground_->Update();

	CheckAllCollision();
}

void GameScene::Draw() {

	skydome_->Draw(*camera_.get());

	ground_->Draw(*camera_.get());
	player_->Draw(*camera_.get());
	for (auto& bullet : playerBullets_) {
		bullet->Draw(*camera_.get());
	}

	for (auto& enemy : enemies_) {
		enemy->Draw(*camera_.get());
	}

	for (auto& enemyBullet : enemyBullets_) {
		enemyBullet->Draw(*camera_.get());
	}
}

void GameScene::CheckAllCollision() {

	Vector3 posA, posB;

#pragma region

	posA = player_->GetWorldPosition();

	for (auto& bullet : enemyBullets_) {

		posB = bullet->GetWorldPosition();

		float length = Vector3::Length(posA - posB);

		if (length <= player_->GetCollisionRadius() + bullet->GetCollisionRadius()) {

			player_->OnCollision();
			bullet->OnCollision();

		}

	}

#pragma endregion

#pragma region

	for (auto& enemy : enemies_) {
		posA = enemy->GetWorldPosition();

		for (auto& bullet : playerBullets_) {

			posB = bullet->GetWorldPosition();

			float length = Vector3::Length(posA - posB);

			if (length <= enemy->GetCollisionRadius() + bullet->GetCollisionRadius()) {

				enemy->OnCollision();
				bullet->OnCollision();

			}

		}

	}
#pragma endregion

#pragma region
	for (auto& playerBullet : playerBullets_) {
		posA = playerBullet->GetWorldPosition();

		for (auto& enemyBullet : enemyBullets_) {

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

void GameScene::AddEnemyBullet(std::unique_ptr<EnemyBullet> enemyBullet) {
	enemyBullets_.push_back(std::move(enemyBullet));
}
void GameScene::AddPlayerBullet(std::unique_ptr<PlayerBullet> playerBullet) {
	playerBullets_.push_back(std::move(playerBullet));

}

void GameScene::SpawnEnemy(const Vector3& pos)
{
	auto enemy = std::make_unique<Enemy>();

	enemy->Initialize(modelEnemy_, modelEnemyBullet_, pos);
	enemy->SetPlayer(player_.get());
	enemy->SetGameScene(this);

	enemies_.push_back(std::move(enemy));
}

void GameScene::LoadEnemyPopData() {
	std::ifstream file;
	file.open("resources/railShooting/enemyPop.csv");
	assert(file.is_open());

	enemyPopCommands << file.rdbuf();

	file.close();
}

void GameScene::UpdateEnemyPopCommands() {

	if (isWaitEnemyPopCommands_) {
		enemyPopCommandsWaitTime_--;
		if (enemyPopCommandsWaitTime_ <= 0) {

			isWaitEnemyPopCommands_ = false;
		}
		return;
	}

	std::string line;

	while (getline(enemyPopCommands, line)) {
		std::istringstream line_stream(line);

		std::string word;

		getline(line_stream, word, ',');

		if (word.find("//") == 0) {
			continue;
		}

		if (word.find("POP") == 0) {

			getline(line_stream, word, ',');
			float x = (float)std::atof(word.c_str());

			getline(line_stream, word, ',');
			float y = (float)std::atof(word.c_str());

			getline(line_stream, word, ',');
			float z = (float)std::atof(word.c_str());


			SpawnEnemy(Vector3(x, y, z));

		} else if (word.find("WAIT") == 0) {
			getline(line_stream, word, ',');

			int32_t waitTime = atoi(word.c_str());

			isWaitEnemyPopCommands_ = true;
			enemyPopCommandsWaitTime_ = waitTime;

			break;
		}

	}

}
void GameScene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();

	railCameraController_->DrawImGui();
#endif

}

void GameScene::Finalize() {}
