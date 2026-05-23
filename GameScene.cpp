#include "GameScene.h"
using namespace EGGEngine;

bool debugCameraActive = false;
bool blurOn = true;
bool noBlurOn = true;


GameScene::GameScene() { Initialize(); }

GameScene::~GameScene() {
	delete camera_;
	delete model_;
	delete debugCamera_;
	delete triangle_;
	delete triangle2_;
	delete tetra_;
	delete sprite_;
	delete eyeGrass_;
	delete modelEyeGrass_;
	delete postEffect_;
}

void GameScene::Initialize() {
	camera_ = new EGGEngine::Camera();
	camera_->Initialize();
	camera_->translate = { 0.0f, 0.0f, -10.0f };

	debugCamera_ = new DebugCamera();
	debugCamera_->Initialize();

	model_ = new Model();
	model_->CreateObject("multiMesh.obj");

	triangle_ = new Triangle();
	triangle_->Initialize();

	triangle2_ = new Triangle();
	triangle2_->Initialize();
	triangle2_->SetColor({ 1.0f, 0.0f, 0.0f, 1.0f });

	tetra_ = new Tetrahedron();
	tetra_->Initialize();

	sprite_ = new Sprite();
	sprite_->Initialize();
	sprite_->LoadTexture("resources/uvChecker.png");

	modelEyeGrass_ = new Model();
	modelEyeGrass_->CreateObject("EyeGrass.obj");

	eyeGrassPosition_ = { 0.0f,0.0f,-1.0f };

	eyeGrass_ = new EyeGrass();
	eyeGrass_->Initialize(camera_,debugCamera_, modelEyeGrass_, light_, eyeGrassPosition_);
	eyeGrass_->CreateStencilPipeline();
	eyeGrass_->SetMode(EyeGrass::Mode::FollowCamera);

	postEffect_ = new PostEffect();
	postEffect_->Initialize();

	trianglePoint_[0] = { -0.5f,-0.5f,0.0f };
	trianglePoint_[1] = { 0.0f,0.5f,0.0f };
	trianglePoint_[2] = { 0.5f,-0.5f,0.0f };

	worldTransform_.Initialize();
	worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	worldTransform_.rotate_ = { 0.0f, 3.14f, 0.0f };
	worldTransform_.translate_ = { 0.0f, 0.0f, 0.0f };
	worldTransform_.TransferMatrix();

	triangleWorldTransform_.Initialize();
	triangleWorldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	triangleWorldTransform_.translate_ = { 0.0f, 0.0f, -1.0f };
	triangleWorldTransform_.TransferMatrix();

	triangle2WorldTransform_.Initialize();
	triangle2WorldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	triangle2WorldTransform_.translate_ = { 1.0f, 1.0f, -2.0f };
	triangle2WorldTransform_.TransferMatrix();

	tetraWorldTransform_.Initialize();
	tetraWorldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
	tetraWorldTransform_.translate_ = { -1.0f, 1.0f, -2.0f };
	tetraWorldTransform_.TransferMatrix();

	light_.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	light_.direction = { 0.0f, -1.0f, 0.0f };
	light_.intensity = 1.0f;

	Audio::GetInstance()->SoundLoadWave("resources/se_suc03.wav", "suc03");

}

void GameScene::Update() {

	//if (Input::GetInstance()->IsMouseButtonTriggered(Input::MouseButton::Left)) {

	//	Audio::GetInstance()->SoundPlayWave("suc03");
	//}

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		debugCameraActive = !debugCameraActive;
	}

	if (debugCameraActive) {
		debugCamera_->Update();
		camera_->viewMatrix = debugCamera_->GetViewMatrix();
		camera_->projectionMatrix = debugCamera_->GetProjectionMatrix();
		camera_->TransferMatrix();

	} else {
		camera_->UpdateMatrix();

	}

#ifdef USE_IMGUI
	ImGui::Begin("Camera");
	ImGui::DragFloat3("Rotate", &camera_->rotate.x, 0.01f);
	ImGui::DragFloat3("Translate", &camera_->translate.x, 0.01f);
	ImGui::End();

	ImGui::Begin("Light");
	ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
	light_.direction = Vector3::Normalize(light_.direction);
	ImGui::ColorEdit4("Color", &light_.color.x);
	ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
	ImGui::End();

	ImGui::Begin("Vision");
	// visionValue をスライダで調整して視覚的に確認できる
	ImGui::SliderFloat("visionValue", &camera_->visionValue, 0.1f, 3.0f);
	float sigma = camera_->CalcBlurSigma(0.0f);
	ImGui::Text("sigma = %.3f", sigma);
	ImGui::End();

	ImGui::Begin("Object");

	ImGui::SliderAngle("Rotate Y", &worldTransform_.rotate_.y, -360.0f, 360.0f);

	ImGui::End();

	ImGui::Begin("Triangle debug");

	ImGui::SliderFloat3("triangle1Translate", &triangleWorldTransform_.translate_.x, -10.0f, 10.0f, "%0.2f");
	ImGui::SliderAngle("triangle1Rotate Y", &triangleWorldTransform_.rotate_.y, -360.0f, 360.0f);
	ImGui::DragFloat3("triangle1Scale", &triangleWorldTransform_.scale_.x, 0.01f, 0.1f, 10.0f);

	ImGui::Separator();

	ImGui::SliderFloat3("triangle2Translate", &triangle2WorldTransform_.translate_.x, -10.0f, 10.0f, "%0.2f");
	ImGui::SliderAngle("triangle2Rotate Y", &triangle2WorldTransform_.rotate_.y, -360.0f, 360.0f);
	ImGui::DragFloat3("triangle2Scale", &triangle2WorldTransform_.scale_.x, 0.01f, 0.1f, 10.0f);

	ImGui::End();

	ImGui::Begin("tetrahedron debug");

	ImGui::SliderFloat3("tetraTranslate", &tetraWorldTransform_.translate_.x, -10.0f, 10.0f,"%0.2f");
	ImGui::SliderAngle("tetrahedronRotateX", &tetraWorldTransform_.rotate_.x, -360.0f, 360.0f);
	ImGui::SliderAngle("tetrahedronRotateY", &tetraWorldTransform_.rotate_.y, -360.0f, 360.0f);
	ImGui::SliderAngle("tetrahedronRotateZ", &tetraWorldTransform_.rotate_.z, -360.0f, 360.0f);
	ImGui::DragFloat3("tetrahedronScale", &tetraWorldTransform_.scale_.x, 0.01f, 0.1f, 10.0f);
	ImGui::End();

	ImGui::Begin("EyeGrass");

	ImGui::DragFloat3("Position", &eyeGrassPosition_.x, 0.01f);

	int currentMode = static_cast<int>(eyeGrass_->GetMode());
	const char* modeNames[] = { "Independence", "FollowCamera", "FollowDebugCamera" };

	if (ImGui::Combo("Mode", &currentMode, modeNames, 3)) {
		eyeGrass_->SetMode(static_cast<EyeGrass::Mode>(currentMode));
	}

	ImGui::End();

	ImGui::Begin("blur on/off");

	ImGui::Checkbox("blur on", &blurOn);
	ImGui::Checkbox("no blur on", &noBlurOn);

	ImGui::End();

#endif

	worldTransform_.TransferMatrix();

	triangleWorldTransform_.TransferMatrix();

	triangle2WorldTransform_.TransferMatrix();

	tetraWorldTransform_.TransferMatrix();

	eyeGrass_->SetPosition(eyeGrassPosition_);
	eyeGrass_->Update();

}

void GameScene::Draw() {

	eyeGrass_->DrawStencil();

	postEffect_->BeginScene();

	model_->Draw(worldTransform_, *camera_, light_);

	triangle_->Draw(
		triangleWorldTransform_,
		trianglePoint_[0],
		trianglePoint_[1],
		trianglePoint_[2],
		*camera_, light_);

	triangle2_->Draw(
		triangle2WorldTransform_,
		trianglePoint_[0],
		trianglePoint_[1],
		trianglePoint_[2],
		*camera_, light_);

	tetra_->Draw(tetraWorldTransform_, *camera_, light_);
	postEffect_->EndScene();

	float sigma = camera_->CalcBlurSigma(0.0f);

	if (blurOn) {
		postEffect_->DrawBlur(sigma);
	}

	if(noBlurOn){
	postEffect_->DrawNoBlur();
	}
	eyeGrass_->Draw();

	sprite_->Draw({ 0.0f,0.0f }, 0.0f, { 1.0f,1.0f }, { 1.0f,1.0f,1.0f,0.0f });
}

void GameScene::Finalize() {}