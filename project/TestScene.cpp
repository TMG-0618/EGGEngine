#include "TestScene.h"
#include<numbers>
#include<iostream>
#include <string>
#include "EGGEngine/Component/BuiltinComponents.h"
#ifdef EGG_EDITOR
#include "EGGEngine/Editor/SceneEditor.h"
#endif

using namespace EGGEngine;

TestScene::~TestScene() {

}

void TestScene::Initialize() {

	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-20.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();
	debugCamera_->SetMode(debugCameraMode_);

	light_ = std::make_unique<Light>();
	light_->Initialize();
	light_->SetLightingMode(LightingMode::kHalfLambert);

	// --- コンポーネント登録(本来はエンジン初期化で1回。二重登録は無視される) ---
	RegisterBuiltinComponents();

	// --- 配置データ読み込み → 実体生成 ---
	// ファイルが無ければ空シーンのまま(エディタで配置して保存すれば作られる)
	sceneData_.LoadFromFile(kSceneFile);
	sceneObjects_.Sync(sceneData_);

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
#ifdef EGG_EDITOR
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

void TestScene::Update(float time) {

	//assert(false && " assertのテスト");

#ifdef EGG_EDITOR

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
}

void TestScene::Draw() {

	sceneObjects_.Draw(*camera_, *light_);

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

	// ※旧 "plane" ウィンドウは Hierarchy / Inspector に置き換えたので削除

	// ライトはシーンのライティング (Inspector の Scene Lighting と同じ値) を編集する。
	// light_ に直接書くと、SceneObjectManager::Draw が入れたシーンの値を上書きしてしまうため
	ImGui::Begin("light");
	{
		SceneLightingData& lighting = sceneData_.lighting;
		bool changed = false;
		changed |= ImGui::SliderFloat3("direction", &lighting.direction.x, -1.0f, 1.0f);
		changed |= ImGui::SliderFloat("intensity", &lighting.intensity, 0.0f, 10.0f);
		changed |= ImGui::ColorEdit4("color", &lighting.color.x);
		if (changed) sceneData_.dirty = true;
	}
	ImGui::End();

	// ---- 音のテスト (wav / mp3 の読み込みと再生) ----
	ImGui::Begin("Audio Test");
	{
		static char path[256] = "resources/z_test.mp3";
		static std::string status = "未読み込み";
		static float bgmVolume = Audio::GetInstance()->GetBGMVolume();
		static float seVolume = Audio::GetInstance()->GetSEVolume();
		Audio* audio = Audio::GetInstance();

		ImGui::InputText("file", path, sizeof(path));
		if (ImGui::Button("Load")) {
			status = audio->SoundLoad(path, "audioTest") ? std::string("読み込み成功 : ") + path : std::string("読み込み失敗 : ") + path;
		}
		ImGui::SameLine();
		if (ImGui::Button("Unload")) { audio->SoundUnLoad("audioTest"); status = "解放しました"; }
		ImGui::TextUnformatted(status.c_str());

		ImGui::BeginDisabled(!audio->IsLoaded("audioTest"));
		if (ImGui::Button("Play SE")) audio->SoundPlay("audioTest");
		ImGui::SameLine();
		if (ImGui::Button("Play BGM (loop)")) audio->SoundPlay("audioTest", true);
		ImGui::EndDisabled();
		if (ImGui::Button("Stop BGM")) audio->StopBGM();
		ImGui::SameLine();
		if (ImGui::Button("Stop All SE")) audio->StopAllSE();
		if (ImGui::SliderFloat("BGM volume", &bgmVolume, 0.0f, 1.0f)) audio->SetBGMVolume(bgmVolume);
		if (ImGui::SliderFloat("SE volume", &seVolume, 0.0f, 1.0f)) audio->SetSEVolume(seVolume);
		ImGui::Text("BGM : %s", audio->IsBGMPlaying() ? "再生中" : "停止");
	}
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

void TestScene::Finalize() {
#ifdef EGG_EDITOR
	SceneEditor::GetInstance()->ClearScene();   // 破棄済みの SceneData を指さないように
#endif
	sceneObjects_.Clear();
}