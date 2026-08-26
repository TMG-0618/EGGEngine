#include "AL3Exam2Title.h"

using namespace EGGEngine;

AL3Exam2Title::~AL3Exam2Title() {

}

void AL3Exam2Title::Initialize() {
	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	light_ = std::make_unique<Light>();
	light_->Initialize();
	light_->SetDirection(Vector3(0.0f, 0.0f, 1.0f));

	modelTitleDash_ = Model::CreateFromOBJ("DashText.obj");
	worldTransformTitleDash_.Initialize();
	worldTransformTitleDash_.translate_ = Vector3(-1.0f, 0.0f, 0.0f);
	worldTransformTitleDash_.rotate_ = Vector3(-1.5708f, 0.0f, 0.0f);

	modelTitleBI_ = Model::CreateFromOBJ("BIText.obj");
	worldTransformTitleBI_.Initialize();
	worldTransformTitleBI_.translate_ = Vector3(-2.5f, 0.0f, 0.0f);
	worldTransformTitleBI_.rotate_ = Vector3(-1.5708f, 0.0f, 0.0f);

	modelPressStart_ = Model::CreateFromOBJ("PressSpaceStart.obj");
	worldTransformPressStart_.Initialize();
	worldTransformPressStart_.translate_ = Vector3(-3.3f, -1.5f, 0.0f);
	worldTransformPressStart_.rotate_ = Vector3(-1.5708f, 0.0f, 0.0f);

	skydomeModel_ = Model::CreateFromOBJ("skyDomeNight.obj");
	skydome_ = std::make_unique<Skydome>();
	skydome_->Initialize(skydomeModel_);
	worldTransformSkydome_.Initialize();
	worldTransformSkydome_.TransferMatrix();
}

void AL3Exam2Title::Update() {

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		SceneManager::GetInstance()->RequestChange(SceneID::AL3Exam2);
	}

	worldTransformPressStart_.TransferMatrix();
	worldTransformTitleDash_.TransferMatrix();
	worldTransformTitleBI_.TransferMatrix();

	if (Input::GetInstance()->IsKeyTriggered(DIK_ESCAPE)){
	
		RequestQuit();
	
	}
}

void AL3Exam2Title::Draw() {

	skydomeModel_->Draw(worldTransformSkydome_, *camera_, *light_);

	modelTitleDash_->Draw(worldTransformTitleDash_, *camera_, *light_);
	modelTitleBI_->Draw(worldTransformTitleBI_, *camera_, *light_);
	modelPressStart_->Draw(worldTransformPressStart_, *camera_, *light_);
}

void AL3Exam2Title::DrawImGui() {

#ifdef _DEBUG
	ImGui::Begin("AL3Exam2Title");

	ImGui::DragFloat3("TitleDash Translate", &worldTransformTitleDash_.translate_.x, 0.01f, -10.0f, 10.0f);
	ImGui::DragFloat3("TitleBI Translate", &worldTransformTitleBI_.translate_.x, 0.01f, -10.0f, 10.0f);
	ImGui::DragFloat3("PressStart Translate", &worldTransformPressStart_.translate_.x, 0.01f, -10.0f, 10.0f);

	ImGui::DragFloat3("TitleDash Rotate", &worldTransformTitleDash_.rotate_.x, 0.01f, -180.0f, 180.0f);
	ImGui::DragFloat3("TitleBI Rotate", &worldTransformTitleBI_.rotate_.x, 0.01f, -180.0f, 180.0f);
	ImGui::DragFloat3("PressStart Rotate", &worldTransformPressStart_.rotate_.x, 0.01f, -180.0f, 180.0f);

	ImGui::End();
#endif

}

void AL3Exam2Title::Finalize() {
	delete modelTitleDash_;
	delete modelTitleBI_;
	delete modelPressStart_;
	delete skydomeModel_;
}