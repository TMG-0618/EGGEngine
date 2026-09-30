#include "GameScene.h"

using namespace EGGEngine;
GameScene::~GameScene() {

}

void GameScene::Initialize() {
	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	light_ = std::make_unique<Light>();
	light_->Initialize();
	light_->SetLightingMode(LightingMode::kHalfLambert);

	player_ = std::make_unique<Player>();



	// --- TileMap本体 ---
	TileMap::GetInstance()->Initialize(32, 256, 1.0f); // テスト用に小さめでOK

	uint32_t cyberTexture = TextureManager::GetInstance()->Load("resources/tileCyber.png");
	TileMap::GetInstance()->RegisterTileType(0, cyberTexture);

	// オブジェクトタイプも試すなら登録
	// TileMap::GetInstance()->RegisterObjectType(TileMap::ObjectType::Goal, "Goal",
	//     Model::CreateFromOBJ("goalFlag.obj"));

	// 既存マップを読むならここでLoad（幅高さが一致しないと弾かれるので注意）
	TileMap::GetInstance()->Load("resources/Stage.json");
#ifdef _DEBUG
	// --- エディタウィンドウ登録 ---
	auto tileMapWindow = std::make_unique<TileMapEditorWindow>();
	tileMapWindow->SetTileMap(TileMap::GetInstance());
	tileMapWindow->SetGameViewWindow(Editor::GetInstance()->GetGameViewWindow());
	tileMapWindow->SetMapFilePath("resources/Stage.json");
	Editor::GetInstance()->AddWindow(std::move(tileMapWindow));

	// --- GameViewWindowにカメラを教える ---
	Editor::GetInstance()->SetGameViewCamera(camera_.get());
	Editor::GetInstance()->SetDebugCamera(debugCamera_.get());

#endif

	player_->Initialize(TileMap::GetInstance(), { 2.0f,2.0f,0.0f });
}

void GameScene::Update(float time) {
#ifdef _DEBUG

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

#endif
	player_->Update(-9.8f / time);
}

void GameScene::Draw() {

	player_->Draw(*camera_, *light_);

	TileMap::GetInstance()->Draw(*camera_, *light_);
}

void GameScene::DrawImGui() {

}

void GameScene::Finalize() {

}