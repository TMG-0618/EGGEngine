#include "CG3Scene.h"
#include<numbers>

using namespace EGGEngine;

CG3Scene::~CG3Scene() {

	delete camera_;
	delete modelPlane;
	delete debugCamera_;
	delete light_;
}

void CG3Scene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	modelPlane = Model::CreateFromOBJ("plane.obj");

	planeWorldTransform_.Initialize();
	planeWorldTransform_.rotate_ = { 0.0f, std::numbers::pi_v<float>, 0.0f };

	light_ = new Light();
	light_->Initialize();
	light_->SetLightingMode(LightingMode::kHalfLambert);
}

void CG3Scene::Update() {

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

	planeWorldTransform_.TransferMatrix();
}

void CG3Scene::Draw() {

	modelPlane->Draw(planeWorldTransform_, *camera_, *light_);

}

void CG3Scene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("plane");

	ImGui::SliderFloat3("position", &planeWorldTransform_.translate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("rotate", &planeWorldTransform_.rotate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("scale", &planeWorldTransform_.scale_.x, -10.0f, 10.0f);


	ImGui::ColorEdit4("color", &planeColor_.x);

	modelPlane->SetColor(planeColor_);


	ImGui::End();

	ImGui::Begin("light");

	ImGui::SliderFloat3("direction", &lightDirection_.x, -10.0f, 10.0f);
	ImGui::SliderFloat("intensity", &lightIntensity_, 0.0f, 10.0f);
	ImGui::ColorEdit4("color", &lightColor_.x);

	light_->SetColor(lightColor_);
	light_->SetDirection(lightDirection_);
	light_->SetIntensity(lightIntensity_);

	ImGui::End();

#endif
}

void CG3Scene::Finalize() {}