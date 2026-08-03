#include "CG3Scene.h"
using namespace EGGEngine;

CG3Scene::~CG3Scene() {

	delete camera_;
	delete sphere_;
	delete debugCamera_;
	delete light_;
}

void CG3Scene::Initialize() {

	camera_ = new Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	sphere_ = new Sphere();
	sphere_->Initialize();

	sphereWorldTransform_.Initialize();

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

	sphereWorldTransform_.TransferMatrix();
}

void CG3Scene::Draw() {

	sphere_->Draw(sphereWorldTransform_,1.0f,Vector4(1.0f,1.0f,1.0f,1.0f), *camera_, *light_);

}

void CG3Scene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("sphere");

	ImGui::SliderFloat3("position", &sphereWorldTransform_.translate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("rotate", &sphereWorldTransform_.rotate_.x, -10.0f, 10.0f);
	ImGui::SliderFloat3("scale", &sphereWorldTransform_.scale_.x, -10.0f, 10.0f);


	ImGui::End();

#endif
}

void CG3Scene::Finalize() {}