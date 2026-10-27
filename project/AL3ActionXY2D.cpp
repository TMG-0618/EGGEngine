#include "AL3ActionXY2D.h"

#include "EGGEngine/Component/BuiltinComponents.h"

#ifdef EGG_EDITOR
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Editor/SceneEditor.h"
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

	// ステージはシーンの物 (JungleBase など) だけ。タイルマップは使わない (読み込みも描画もしない)
	sceneData_.LoadFromFile(kSceneFile);
	sceneObjects_.Sync(sceneData_);

#ifdef EGG_EDITOR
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
}

void AL3ActionXY2D::DrawImGui() {}

void AL3ActionXY2D::Finalize() {
#ifdef EGG_EDITOR
	EGGEngine::SceneEditor::GetInstance()->ClearScene();
#endif
	sceneObjects_.Clear();
}
