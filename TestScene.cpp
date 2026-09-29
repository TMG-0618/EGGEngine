#include "TestScene.h"
#include<numbers>
#include<iostream>

using namespace EGGEngine;

TestScene::~TestScene() {

	delete camera_;
	delete model_;
	delete debugCamera_;
	delete light_;
	delete particle_;
}

void TestScene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-20.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	model_ = Model::CreateFromOBJ("plane.obj");

	modelWorldTransform_.Initialize();
	modelWorldTransform_.rotate_ = { 0.0f, std::numbers::pi_v<float>, 0.0f };

	light_ = new Light();
	light_->Initialize();
	light_->SetLightingMode(LightingMode::kHalfLambert);

	particle_ = Particle::Create(100, "resources/circle.png"); // maxInstance=10, テクスチャは適宜差し替え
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
	// TileMap::GetInstance()->RegisterObjectType(TileMap::ObjectType::Goal, "Goal",
	//     std::unique_ptr<Model>(Model::CreateFromOBJ("goalFlag.obj")));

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
	Editor::GetInstance()->SetGameViewCamera(camera_);
	Editor::GetInstance()->SetDebugCamera(debugCamera_);

#endif
}

void TestScene::Update(float time) {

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

	particle_->Update(*camera_, time);

	modelWorldTransform_.TransferMatrix();
}

void TestScene::Draw() {


	//model_->Draw(modelWorldTransform_, *camera_, *light_);
	particle_->Draw();

	TileMap::GetInstance()->Draw(*camera_, *light_);
}

void TestScene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("FPS");

	Time* time = Time::GetInstance();

	ImGui::Text("FPS : %.3f", time->GetFPS());

	int fpsInterval = time->GetFPSUpdateInterval();

	const char* fpsItems[] = {
		"1 Frame",
		"15 Frames",
		"30 Frames",
		"60 Frames"
	};

	int fpsValues[] = {
		1,
		15,
		30,
		60
	};

	int currentIndex = 0;

	for (int i = 0; i < 4; i++) {

		if (fpsInterval == fpsValues[i]) {
			currentIndex = i;
			break;
		}
	}

	if (ImGui::Combo(
		"FPS Update Interval",
		&currentIndex,
		fpsItems,
		4
	)) {
		time->SetFPSUpdateInterval(
			fpsValues[currentIndex]
		);
	}

	ImGui::End();

	ImGui::Begin("plane");

	ImGui::SliderFloat3("position", &modelWorldTransform_.translate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("rotate", &modelWorldTransform_.rotate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("scale", &modelWorldTransform_.scale_.x, -10.0f, 10.0f);

	ImGui::ColorEdit4("color", &modelColor_.x);

	model_->SetColor(modelColor_);

	ImGui::Combo("blend mode", reinterpret_cast<int*>(&modelBlendMode_), "Normal\0None\0Add\0Subtract\0Multiply\0Screen\0");

	ImGui::End();

	ImGui::Begin("light");

	ImGui::SliderFloat3("direction", &lightDirection_.x, -1.0f, 1.0f);
	ImGui::SliderFloat("intensity", &lightIntensity_, 0.0f, 10.0f);
	ImGui::ColorEdit4("color", &lightColor_.x);

	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);

	ImGui::End();

	ImGui::Begin("Particle");

	if (ImGui::Button("Emit")) {

		particle_->Emit({ RandomFloat(-0.5f,0.5f),RandomFloat(-0.5f,0.5f),0.0f },
			{ RandomFloat(-0.5f,0.5f),RandomFloat(-0.5f,0.5f),0.0f },
			RandomFloat(1.0f, 3.0f),
			{ RandomFloat(0.0f,1.0f),RandomFloat(0.0f,1.0f),RandomFloat(0.0f,1.0f),1.0f }
		);
	}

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

void TestScene::Finalize() {}