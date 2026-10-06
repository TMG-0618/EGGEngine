#include "CG3Scene.h"
#include<numbers>
#include "EGGEngine/Component/PlayerController.h"
#ifdef _DEBUG
#include "EGGEngine/Editor/SceneEditor.h"
#endif
using namespace EGGEngine;

CG3Scene::~CG3Scene() {

}

void CG3Scene::Initialize() {

	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	model_ = Model::CreateFromOBJ("plane.obj");

	modelWorldTransform_.Initialize();
	modelWorldTransform_.rotate_ = { 0.0f, std::numbers::pi_v<float>, 0.0f };

	light_ = std::make_unique<Light>();
	light_->Initialize();
	light_->SetLightingMode(LightingMode::kHalfLambert);

	particle_ = Particle::Create(100, "resources/circle.png");
	particle_->SetInstanceCount(100);

	for (uint32_t i = 0; i < 10; ++i) {
		auto& t = particle_->GetTransform(i);
		t.translate = { RandomFloat(-0.1f, 0.1f), RandomFloat(-0.1f, 0.1f), 0.0f };
		t.scale = { 1.0f, 1.0f, 1.0f };
		particle_->SetInstanceColor(i, { RandomFloat(0.0f,1.0f), RandomFloat(0.0f,1.0f), RandomFloat(0.0f,1.0f), 1.0f });

		particle_->SetVelocity(i, { RandomFloat(-0.5f, 0.5f), RandomFloat(-0.5f, 0.5f), 0.0f }); // 上方向中心にばらけさせる例
		particle_->SetLifeTime(i, RandomFloat(1.0f, 3.0f)); // 1〜3秒でバラバラに消える
	}

	// --- TileMap本体 ---
	TileMap::GetInstance()->Initialize(16, 16, 1.0f); // テスト用に小さめでOK

	uint32_t cyberTexture = TextureManager::GetInstance()->Load("resources/tileCyber.png");
	TileMap::GetInstance()->RegisterTileType(0, cyberTexture);

	// オブジェクトタイプも試すなら登録
	TileMap::GetInstance()->RegisterObjectType(TileMap::ObjectType::Goal, "Goal",
		Model::CreateFromOBJ("goalFlag.obj"));

	// 既存マップを読むならここでLoad（幅高さが一致しないと弾かれるので注意）
	TileMap::GetInstance()->Load("resources/TileMap.json");
#ifdef _DEBUG
	// --- エディタウィンドウ登録 ---
	auto tileMapWindow = std::make_unique<TileMapEditorWindow>();
	tileMapWindow->SetTileMap(TileMap::GetInstance());
	tileMapWindow->SetGameViewWindow(Editor::GetInstance()->GetGameViewWindow());
	tileMapWindow->SetMapFilePath("resources/TileMap.json");
	Editor::GetInstance()->AddWindow(std::move(tileMapWindow));

	// --- GameViewWindowにカメラを教える ---
	Editor::GetInstance()->SetGameViewCamera(camera_.get());
	Editor::GetInstance()->SetDebugCamera(debugCamera_.get());

	// --- シーン配置エディタ(Hierarchy / Inspector / ギズモ)に、このシーンのデータを渡す ---
	SceneEditor::GetInstance()->SetScene(&sceneData_, &sceneObjects_, kSceneFile);
#else
	// Release にはエディタが無いので、最初から Play 状態(コンポーネント実行開始)
	sceneObjects_.StartPlay(sceneData_);
#endif
}

void CG3Scene::Update(float time) {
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

	} else if (!sceneObjects_.ApplyActiveCamera(*camera_)) {
		camera_->UpdateMatrix();
		camera_->TransferMatrix();
	}

#else
	if (!sceneObjects_.ApplyActiveCamera(*camera_)) {
		camera_->UpdateMatrix();
		camera_->TransferMatrix();
	}
#endif

	// コンポーネントを動かす(Play 中のみ。編集中は何もしない)
	sceneObjects_.UpdateComponents(time);

	// データ(SceneData) → 実体(Model/WorldTransform) を同期
	// エディタでの追加・削除・移動はここで次フレームに反映される
	sceneObjects_.Sync(sceneData_);

	particle_->Update(*camera_, time);

	modelWorldTransform_.TransferMatrix();
}

void CG3Scene::Draw() {

	sceneObjects_.Draw(*camera_, *light_);
	//model_->Draw(modelWorldTransform_, *camera_, *light_);

	particle_->Draw();

}

void CG3Scene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("plane");

	ImGui::SliderFloat3("position", &modelWorldTransform_.translate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("rotate", &modelWorldTransform_.rotate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("scale", &modelWorldTransform_.scale_.x, -10.0f, 10.0f);


	ImGui::ColorEdit4("color", &modelColor_.x);

	model_->SetColor(modelColor_);

	ImGui::Combo("blend mode", reinterpret_cast<int*>(&modelBlendMode_), "Normal\0None\0Add\0Subtract\0Multiply\0Screen\0");

	ImGui::End();

	ImGui::Begin("light");

	ImGui::SliderFloat3("direction", &lightDirection_.x, -10.0f, 10.0f);
	ImGui::SliderFloat("intensity", &lightIntensity_, 0.0f, 10.0f);
	ImGui::ColorEdit4("color", &lightColor_.x);

	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);

	ImGui::End();

	ImGui::Begin("particle");
	if (ImGui::Button("EmitExplotion")) {

		particle_->SpawnExplosionParticle({ 0.0f,0.0f,0.0f }, { 1.0f,1.0f,1.0f },
			{ -1.0f,-1.0f,-1.0f }, { 1.0f,1.0f,1.0f },
			1.0f, 3.0f,
			10,
			{ 0.0f,0.0f,0.0f,1.0f }, { 1.0f,1.0f,1.0f,1.0f }
		);
	}
	ImGui::End();

#endif
}

void CG3Scene::Finalize() {}