#include "AL3Exam2Clear.h"

using namespace EGGEngine;

AL3Exam2Clear::~AL3Exam2Clear() {

}

void AL3Exam2Clear::Initialize() {
	camera_ = std::make_unique<EGGEngine::Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f, 0.0f, -10.0f };
	light_ = std::make_unique<EGGEngine::Light>();
	light_->Initialize();
	light_->SetDirection(Vector3(0.0f, 0.0f, 1.0f));

	modelGameClear_ = Model::CreateFromOBJ("AL3Exam2GameClear.obj");
	worldTransformGameClear_.Initialize();
	worldTransformGameClear_.translate_ = { -3.3f,0.5f,0.0f };
	worldTransformGameClear_.rotate_ = { -1.57f,0.0f,0.0f };
	worldTransformGameClear_.TransferMatrix();

	skydomeModel_ = Model::CreateFromOBJ("skyDomeNight.obj");
	skydome_ = std::make_unique<Skydome>();
	skydome_->Initialize(skydomeModel_);
	worldTransformSkydome_.Initialize();
	worldTransformSkydome_.TransferMatrix();
}

void AL3Exam2Clear::Update() {

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		SceneManager::GetInstance()->RequestChange(SceneID::AL3Exam2Title);
	}

	worldTransformGameClear_.TransferMatrix();

}

void AL3Exam2Clear::Draw() {

	skydomeModel_->Draw(worldTransformSkydome_, *camera_, *light_);

	modelGameClear_->Draw(worldTransformGameClear_, *camera_, *light_);

}

void AL3Exam2Clear::DrawImGui() {

#ifdef _DEBUG

	ImGui::Begin("AL3Exam2Clear");

	ImGui::DragFloat3("TextTranslate", &worldTransformGameClear_.translate_.x, 0.1f);
	ImGui::DragFloat3("TextRotate", &worldTransformGameClear_.rotate_.x, 0.1f);

	ImGui::End();

#endif 

}

void AL3Exam2Clear::Finalize() {
	delete modelGameClear_;
	delete skydomeModel_;

}