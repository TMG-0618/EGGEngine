#include "AL3ActionXY2D.h"

#include "EGGEngine/Component/BuiltinComponents.h"
#include "EGGEngine/TextureManager/TextureManager.h"

#include <filesystem>

#ifdef EGG_EDITOR
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Editor/TileMapEditorWindow.h"
#endif

AL3ActionXY2D::~AL3ActionXY2D() = default;

void AL3ActionXY2D::Initialize() {
	EGGEngine::RegisterBuiltinComponents();
	camera_ = std::make_unique<EGGEngine::Camera>();
	camera_->Initialize();
	camera_->translate = { 6.0f, 4.6f, -10.0f };
	debugCamera_ = std::make_unique<EGGEngine::DebugCamera>();
	debugCamera_->Initialize();
	light_ = std::make_unique<EGGEngine::Light>();
	light_->Initialize();
	light_->SetLightingMode(EGGEngine::LightingMode::kHalfLambert);

	// XY盤面にZ方向の通路レイヤーを5枚用意する。Q/Eで奥行きを移動する。
	auto* tileMap = EGGEngine::TileMap::GetInstance();
	constexpr int fieldWidth = 64;
	tileMap->Initialize(fieldWidth, 16, 5, 1.0f, EGGEngine::TileMap::LayerAxis::Z);
	tileMap->RegisterTileType(0, EGGEngine::TextureManager::GetInstance()->Load("resources/tileCyber.png"));
	tileMap->RegisterObjectType(EGGEngine::TileMap::ObjectType::Goal, "Goal",
		EGGEngine::Model::CreateFromOBJ("goalFlag.obj"));
	tileMap->RegisterObjectType(EGGEngine::TileMap::ObjectType::Spike, "Spike",
		EGGEngine::Model::CreateFromOBJ("AL3Exam2Spike.obj"));
	std::filesystem::create_directories("resources/maps");
	const bool loadedMap = tileMap->Load(kTileMapFile);
	if (!loadedMap) {
		for (int layer = 0; layer < tileMap->GetLayerCount(); ++layer) {
			for (int x = 0; x < fieldWidth; ++x) tileMap->SetTile(x, 0, layer, 0);
		}
	}
	// 既存マップの配置を保ったまま、ボス戦用に右方向へ24マス拡張する。
	if (tileMap->GetWidth() < fieldWidth) tileMap->SetMapSize(fieldWidth, tileMap->GetHeight());
	for (int layer = 0; layer < tileMap->GetLayerCount(); ++layer) {
		for (int x = 0; x < fieldWidth; ++x) {
			const auto* floor = tileMap->GetTile(x, 0, layer);
			if (!floor || !floor->active || !floor->hasCollision) tileMap->SetTile(x, 0, layer, 0);
		}
	}
	if (tileMap->IsDirty()) tileMap->Save(kTileMapFile);
	tileMap->ClearDirty();

	sceneData_.LoadFromFile(kSceneFile);
	sceneObjects_.Sync(sceneData_);

#ifdef EGG_EDITOR
	auto tileMapWindow = std::make_unique<EGGEngine::TileMapEditorWindow>();
	tileMapWindow->SetTileMap(tileMap);
	tileMapWindow->SetGameViewWindow(EGGEngine::Editor::GetInstance()->GetGameViewWindow());
	tileMapWindow->SetDebugCamera(debugCamera_.get());
	tileMapWindow->SetMapFilePath(kTileMapFile);
	EGGEngine::Editor::GetInstance()->AddWindow(std::move(tileMapWindow));
	EGGEngine::Editor::GetInstance()->SetGameViewCamera(camera_.get());
	EGGEngine::Editor::GetInstance()->SetDebugCamera(debugCamera_.get());
	EGGEngine::SceneEditor::GetInstance()->SetScene(&sceneData_, &sceneObjects_, kSceneFile);
#else
	sceneObjects_.StartPlay(sceneData_);
#endif
}

void AL3ActionXY2D::Update(float time) {
#ifdef EGG_EDITOR
	if (EGGEngine::Input::GetInstance()->IsKeyTriggered(DIK_C)) debugCameraActive_ = !debugCameraActive_;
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
	sceneObjects_.UpdateComponents(time);
	sceneObjects_.Sync(sceneData_);
}

void AL3ActionXY2D::Draw() {
	sceneObjects_.Draw(*camera_, *light_);
	EGGEngine::TileMap::GetInstance()->Draw(*camera_, *light_);
}

void AL3ActionXY2D::DrawImGui() {}

void AL3ActionXY2D::Finalize() {
#ifdef EGG_EDITOR
	EGGEngine::SceneEditor::GetInstance()->ClearScene();
	EGGEngine::Editor::GetInstance()->RemoveWindow("Tile Map");
#endif
	sceneObjects_.Clear();
}
