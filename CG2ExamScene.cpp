#include "CG2ExamScene.h"
#include<numbers>

using namespace EGGEngine;

CG2ExamScene::~CG2ExamScene() {

	delete spriteUVChecker_;
	delete modelPlane_;
	delete modelUtahTeapot_;
}

void CG2ExamScene::Initialize() {

	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	light_ = std::make_unique<Light>();
	light_->Initialize();
	lightDirection_ = { 0.0f,-1.0f,0.0f };
	lightColor_ = { 1.0f,1.0f,1.0f,1.0f };
	lightIntensity_ = 1.0f;
	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);
	light_->SetLightingMode(lightingMode_);

	textureHandleUVChecker_ = TextureManager::Load("resources/uvChecker.png");
	spritePosition_ = { 0.0f,0.0f };
	spriteRotate_ = 0.0f;
	spriteScale_ = { 1.0f,1.0f };
	spriteAnchorPoint_ = { 0.0f,0.0f };
	spriteUVChecker_ = Sprite::Create(textureHandleUVChecker_, spritePosition_);
	spriteUVChecker_->SetRotation(spriteRotate_);
	spriteUVChecker_->SetScale(spriteScale_);
	spriteUVChecker_->SetUVTransform(uvScale_, uvRotate_, uvTranslate_);

	modelPlane_ = Model::CreateFromOBJ("plane.obj");
	worldTransformPlane_.Initialize();
	worldTransformPlane_.rotate_.y = std::numbers::pi_v<float>;

	sphere_ = std::make_unique<Sphere>();
	sphere_->Initialize();
	worldTransformSphere_.Initialize();

	modelUtahTeapot_ = Model::CreateFromOBJ("teapot.obj");
	worldTransformUtahTeapot_.Initialize();

	Audio::GetInstance()->Initialize();
	Audio::GetInstance()->SoundLoadWave("resources/se_suc03.wav", "pinpon");

}

void CG2ExamScene::Update() {

#ifdef _DEBUG

	if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) {
		SceneManager::GetInstance()->RequestChange(SceneID::CG3);
	}


	if (Input::GetInstance()->IsKeyTriggered(DIK_F2)) {
		SceneManager::GetInstance()->RequestChange(SceneID::Game);
	}
	if (Input::GetInstance()->IsKeyTriggered(DIK_F3)) {
		SceneManager::GetInstance()->RequestChange(SceneID::TR);
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		debugCameraActive_ = !debugCameraActive_;
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_P)) {
		Audio::GetInstance()->SoundPlayWave("pinpon");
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

	worldTransformSphere_.TransferMatrix();
	worldTransformPlane_.TransferMatrix();
	worldTransformUtahTeapot_.TransferMatrix();

}

void CG2ExamScene::Draw() {

	if (isVisibleSprite_) {
		spriteUVChecker_->Draw();
	}

	sphere_->Draw(worldTransformSphere_, 1.0f, Vector4(1.0f, 1.0f, 1.0f, 1.0f), *camera_, *light_, textureHandleUVChecker_);

	modelPlane_->Draw(worldTransformPlane_, *camera_, *light_);
	modelUtahTeapot_->Draw(worldTransformUtahTeapot_, *camera_, *light_);
}

void CG2ExamScene::DrawImGui() {

#ifdef USE_IMGUI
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

	// Directionは必ず正規化
	lightDirection_ = Vector3::Normalize(lightDirection_);

	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);
	light_->SetLightingMode(lightingMode_);

	ImGui::Begin("Sprite");

	ImGui::CheckboxFlags("isVisible", &isVisibleSprite_,1);
	ImGui::DragFloat2("Position", &spritePosition_.x, 1.0f, -100.0f, 1280.0f);
	ImGui::DragFloat("Rotate", &spriteRotate_, 0.01f, -100.0f, 1280.0f);
	ImGui::DragFloat2("Scale", &spriteScale_.x, 0.01f, -100.0f, 1280.0f);
	ImGui::DragFloat2("anchorPoint", &spriteAnchorPoint_.x, 0.01f, -1.0f, 1.0f);

	spriteUVChecker_->SetPosition(spritePosition_);
	spriteUVChecker_->SetRotation(spriteRotate_);
	spriteUVChecker_->SetScale(spriteScale_);
	spriteUVChecker_->SetAnchorPoint(spriteAnchorPoint_);

	ImGui::SeparatorText("uvTransform");

	ImGui::DragFloat2("uvTranslate", &uvTranslate_.x, 0.1f, -100.0f, 100.0f);
	ImGui::DragFloat("uvRotate", &uvRotate_, 0.01f, -3.14f, 3.14f);
	ImGui::DragFloat2("uvScale", &uvScale_.x, 0.01f, -100.0f, 100.0f);

	spriteUVChecker_->SetUVTransform(uvScale_, uvRotate_, uvTranslate_);

	ImGui::End();

	ImGui::Begin("plane");

	ImGui::DragFloat3("Translate", &worldTransformPlane_.translate_.x, 0.1f, -100.0f, 100.0f);
	ImGui::DragFloat3("Rotate", &worldTransformPlane_.rotate_.x, 0.01f, -100.0f, 100.0f);
	ImGui::DragFloat3("Scale", &worldTransformPlane_.scale_.x, 0.1f, -100.0f, 100.0f);

	ImGui::End();

	ImGui::Begin("teapot");

	ImGui::DragFloat3("Translate", &worldTransformUtahTeapot_.translate_.x, 0.1f, -100.0f, 100.0f);
	ImGui::DragFloat3("Rotate", &worldTransformUtahTeapot_.rotate_.x, 0.01f, -100.0f, 100.0f);
	ImGui::DragFloat3("Scale", &worldTransformUtahTeapot_.scale_.x, 0.1f, -100.0f, 100.0f);

	ImGui::End();

	ImGui::Begin("sphere");

	ImGui::DragFloat3("Translate", &worldTransformSphere_.translate_.x, 0.1f, -100.0f, 100.0f);
	ImGui::DragFloat3("Rotate", &worldTransformSphere_.rotate_.x, 0.01f, -100.0f, 100.0f);
	ImGui::DragFloat3("Scale", &worldTransformSphere_.scale_.x, 0.1f, -100.0f, 100.0f);

	ImGui::End();

	ImGui::Begin("DebugKey");

	ImGui::Text("press Space DebugCamera on/off");
	ImGui::Text("press P sound play");

	ImGui::End();
#endif
}

void CG2ExamScene::Finalize() {}