#include "GameScene.h"
using namespace EGGEngine;

bool blurOn = true;
bool noBlurOn = true;

GameScene::GameScene() { Initialize(); }

GameScene::~GameScene() {
    delete postEffect_;
    delete camera_;
    delete model_;
	delete model2_;
	delete modelEyeGrass_;
	delete eyeGrass_;
}

void GameScene::Initialize() {
    camera_ = new Camera();
    camera_->Initialize();
    camera_->translate = { 0.0f, 0.0f, -10.0f };
    camera_->visionValue = 1.0f; // 正常視力

    model_ = new Model();
    model_->CreateObject("multiMesh.obj");

	model2_ = new Model();
	model2_->CreateObject("plane.obj");
	worldTransform2_.Initialize();
	worldTransform2_.scale_ = { 1.0f, 1.0f, 1.0f };
	worldTransform2_.rotate_ = { 0.0f, 3.14f, 0.0f };
	worldTransform2_.translate_ = { 2.0f, 2.0f, 0.0f };
	worldTransform2_.matWorld_ = Matrix4x4::MakeAffinMatrix(
		worldTransform2_.scale_, worldTransform2_.rotate_, worldTransform2_.translate_);
	worldTransform2_.TransferMatrix();

    modelEyeGrass_ = new Model();
    modelEyeGrass_->CreateObject("EyeGrass.obj");

	eyeGrass_ = new EyeGrass();
	eyeGrass_->Initialize(camera_, modelEyeGrass_,light_, eyeGrassPosition_);
    eyeGrass_->CreateStencilPipeline();

    worldTransform_.Initialize();
    worldTransform_.scale_ = { 1.0f, 1.0f, 1.0f };
    worldTransform_.rotate_ = { 0.0f, 3.14f, 0.0f };
    worldTransform_.translate_ = { 0.0f, 0.0f, 0.0f };
    worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
        worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
    worldTransform_.TransferMatrix();

    light_.color = { 1.0f, 1.0f, 1.0f, 1.0f };
    light_.direction = { 0.0f, -1.0f, 0.0f };
    light_.intensity = 1.0f;

    // PostEffect 初期化（DirectXCommon の後に呼ぶ）
    postEffect_ = new PostEffect();
    postEffect_->Initialize();
}

void GameScene::Update() {
    if (Input::GetInstance()->IsKeyDown(DIK_LEFT)) { camera_->translate.x -= 0.1f; }
    if (Input::GetInstance()->IsKeyDown(DIK_RIGHT)) { camera_->translate.x += 0.1f; }
    if (Input::GetInstance()->IsKeyDown(DIK_UP)) { camera_->translate.z += 0.1f; }
    if (Input::GetInstance()->IsKeyDown(DIK_DOWN)) { camera_->translate.z -= 0.1f; }

    worldTransform_.matWorld_ = Matrix4x4::MakeAffinMatrix(
        worldTransform_.scale_, worldTransform_.rotate_, worldTransform_.translate_);
    worldTransform_.TransferMatrix();

    camera_->UpdateMatrix();

#ifdef USE_IMGUI
    ImGui::Begin("Camera");
    ImGui::DragFloat3("Rotate", &camera_->rotate.x, 0.01f);
    ImGui::DragFloat3("Translate", &camera_->translate.x, 0.01f);
    ImGui::End();

    ImGui::Begin("Vision");
    // visionValue をスライダで調整して視覚的に確認できる
    ImGui::SliderFloat("visionValue", &camera_->visionValue, 0.1f, 3.0f);
    float sigma = camera_->CalcBlurSigma(0.0f);
    ImGui::Text("sigma = %.3f", sigma);
    ImGui::End();

    ImGui::Begin("Light");
    ImGui::DragFloat3("Direction", &light_.direction.x, 0.01f, -1.0f, 1.0f);
    light_.direction = Vector3::Normalize(light_.direction);
    ImGui::ColorEdit4("Color", &light_.color.x);
    ImGui::DragFloat("Intensity", &light_.intensity, 0.01f, 0.0f, 10.0f);
    ImGui::End();

    ImGui::Begin("EyeGrass");

	ImGui::DragFloat3("Position", &eyeGrassPosition_.x, 0.01f);

    ImGui::End();

    ImGui::Begin("blur on/off");

    ImGui::Checkbox("blur on", &blurOn);
	ImGui::Checkbox("no blur on", &noBlurOn);

    ImGui::End();

#endif

	eyeGrass_->SetPosition(eyeGrassPosition_);
	eyeGrass_->Update();

}

void GameScene::Draw() {

    eyeGrass_->DrawStencil();

    // --- オフスクリーン RT へ切り替えて通常描画 ---
    postEffect_->BeginScene();

    model_->Draw(worldTransform_, *camera_, light_);
	model2_->Draw(worldTransform2_, *camera_, light_);


    postEffect_->EndScene();

    // --- バックバッファへ blur 付きで転写 ---
    // 眼鏡なし（correctionValue = 0.0f）の sigma を渡す
    float sigma = camera_->CalcBlurSigma(0.0f);

    if (blurOn) {
        postEffect_->DrawBlur(sigma);
    }

    if (noBlurOn) {
        postEffect_->DrawNoBlur();
    }

	eyeGrass_->Draw();
}

void GameScene::Finalize() {}