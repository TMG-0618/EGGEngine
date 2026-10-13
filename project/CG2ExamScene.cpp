#include "CG2ExamScene.h"
#include<numbers>
#include <algorithm>
#include <iterator>
#include <string>

namespace {
	// Object3d で切り替えられるモデル (ModelManager::Load に渡すファイル名)
	const char* const kObject3dModelFiles[] = {
		"teapot.obj",
		"bunny.obj",
		"suzanne.obj",
		"multiMesh.obj",
	};
	constexpr int kObject3dModelFileCount = static_cast<int>(std::size(kObject3dModelFiles));
}

using namespace EGGEngine;

CG2ExamScene::~CG2ExamScene() {

}

void CG2ExamScene::Initialize() {

	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f,4.0f,-20.0f };
	camera_->rotate = {0.3f,0.0f,0.0f};

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	postEffect_ = std::make_unique<PostEffect>();
	postEffect_->Initialize();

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
	spriteScale_ = { 0.5f,0.5f };
	spriteAnchorPoint_ = { 0.0f,0.0f };
	spriteUVChecker_ = Sprite::Create(textureHandleUVChecker_, spritePosition_);
	spriteUVChecker_->SetRotation(spriteRotate_);
	spriteUVChecker_->SetScale(spriteScale_);
	spriteUVChecker_->SetUVTransform(uvScale_, uvRotate_, uvTranslate_);

	modelPlane_ = ModelManager::Load("plane.obj");
	worldTransformPlane_.Initialize();
	worldTransformPlane_.rotate_.y = std::numbers::pi_v<float>;
	worldTransformPlane_.translate_ = { -8.0f,0.0f,0.0f };

	sphere_ = std::make_unique<Sphere>();
	sphere_->Initialize();
	worldTransformSphere_.Initialize();
	worldTransformSphere_.translate_ = { 0.0f,0.0f,0.0f };

	modelUtahTeapot_ = ModelManager::Load("teapot.obj");
	worldTransformUtahTeapot_.Initialize();
	worldTransformUtahTeapot_.rotate_.y = std::numbers::pi_v<float>;
	worldTransformUtahTeapot_.translate_ = { 8.0f,0.0f,0.0f };

	modelStanfordBunny_ = ModelManager::Load("bunny.obj");
	worldTransformStanfordBunny_.Initialize();
	worldTransformStanfordBunny_.rotate_.y = std::numbers::pi_v<float>;
	worldTransformStanfordBunny_.translate_ = { 0.0f,0.0f,8.0f };


	modelMultiMesh_ = ModelManager::Load("multiMesh.obj");
	worldTransformMultiMesh_.Initialize();
	worldTransformMultiMesh_.rotate_.y = std::numbers::pi_v<float>;
	worldTransformMultiMesh_.translate_ = { -8.0f,0.0f,8.0f };

	modelMultiMaterial_ = ModelManager::Load("multiMaterial.obj");
	worldTransformMultiMaterial_.Initialize();
	worldTransformMultiMaterial_.rotate_.y = std::numbers::pi_v<float>;
	worldTransformMultiMaterial_.translate_ = { 8.0f,0.0f,8.0f };

	modelSuzanne_ = ModelManager::Load("suzanne.obj");
	worldTransformSuzanne_.Initialize();
	worldTransformSuzanne_.rotate_.y = std::numbers::pi_v<float>;
	worldTransformSuzanne_.translate_ = { 0.0f,0.0f,16.0f };

	// Object3d : モデルは ModelManager が一括管理しているので、
	// 同じモデルを使うオブジェクトが何個あってもファイルを読むのは 1 回だけ
	// (0 番と 1 番は上の modelUtahTeapot_ と同じ teapot.obj を共有している)
	// 色はオブジェクトごとに持てるので、同じモデルでも 0 番は赤、1 番は青で描ける
	const Vector4 initialColors[kObject3dCount] = {
		{ 1.0f, 0.3f, 0.3f, 1.0f },
		{ 0.3f, 0.5f, 1.0f, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f },
	};
	for (int i = 0; i < kObject3dCount; ++i) {
		objectModelIndex_[i] = (i < 2) ? 0 : 1;
		objects_[i] = Object3d::Create(kObject3dModelFiles[objectModelIndex_[i]]);
		objects_[i]->SetTranslate({ -6.0f + 6.0f * static_cast<float>(i), 5.0f, 0.0f });
		objects_[i]->SetRotate({ 0.0f, std::numbers::pi_v<float>, 0.0f });

		objectColor_[i] = initialColors[i];
		objectUseColor_[i] = (i < 2);
		if (objectUseColor_[i]) {
			objects_[i]->SetColor(objectColor_[i]);
		}
	}

	//Audio::GetInstance()->Initialize();
	Audio::GetInstance()->SoundLoadWave("resources/se_suc03.wav", "pinpon");

}

void CG2ExamScene::Update(float time) {
	time;
#ifdef EGG_EDITOR

	if (Input::GetInstance()->IsKeyTriggered(DIK_SPACE)) {
		debugCameraActive_ = !debugCameraActive_;
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_P) || Input::GetInstance()->IsGamePadButtonTriggered(Input::GamePadButton::A)) {
		Audio::GetInstance()->SoundPlayWave("pinpon");
	}

	if (Input::GetInstance()->IsKeyTriggered(DIK_B)) {
		isBlurOn_ = !isBlurOn_;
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
	worldTransformStanfordBunny_.TransferMatrix();
	worldTransformMultiMesh_.TransferMatrix();
	worldTransformMultiMaterial_.TransferMatrix();
	worldTransformSuzanne_.TransferMatrix();

	// オブジェクトごとのワールド行列を更新
	for (auto& object : objects_) {
		object->Update();
	}
}

void CG2ExamScene::Draw() {


	if (isBlurOn_) {
		postEffect_->BeginScene();
	}
	if (isVisibleSprite_) {
		spriteUVChecker_->Draw();
	}

	if (isVisibleSprite_) {
		spriteUVChecker_->Draw();
	}

	if (isVisibleSphere_) {
		sphere_->Draw(worldTransformSphere_, 1.0f,
			Vector4(1, 1, 1, 1), *camera_, *light_, textureHandleUVChecker_);
	}

	if (isVisiblePlane_) {
		modelPlane_->Draw(worldTransformPlane_, *camera_, *light_);
	}

	if (isVisibleTeapot_) {
		modelUtahTeapot_->Draw(worldTransformUtahTeapot_, *camera_, *light_);
	}

	if (isVisibleBunny_) {
		modelStanfordBunny_->Draw(worldTransformStanfordBunny_, *camera_, *light_);
	}

	if (isVisibleMultiMesh_) {
		modelMultiMesh_->Draw(worldTransformMultiMesh_, *camera_, *light_);
	}

	if (isVisibleMultiMaterial_) {
		modelMultiMaterial_->Draw(worldTransformMultiMaterial_, *camera_, *light_);
	}
	
	if (isVisibleSuzanne_) {
		modelSuzanne_->Draw(worldTransformSuzanne_, *camera_, *light_);
	}

	if (isVisibleObject3d_) {
		for (auto& object : objects_) {
			object->Draw(*camera_, *light_);
		}
	}

	if (isBlurOn_) {
		postEffect_->EndScene();
	}

	if (isBlurOn_) {
		postEffect_->DrawBlur2Pass(camera_->CalcBlurSigma(),
			Renderer::GetInstance()->GetSceneTexture().GetRTVHandle());
	}

}

void CG2ExamScene::DrawImGui() {

#ifdef USE_IMGUI

	ImGui::Begin("Visible");

	ImGui::Checkbox("Sprite", &isVisibleSprite_);
	ImGui::Checkbox("Sphere", &isVisibleSphere_);
	ImGui::Checkbox("Plane", &isVisiblePlane_);
	ImGui::Checkbox("Teapot", &isVisibleTeapot_);
	ImGui::Checkbox("Bunny", &isVisibleBunny_);
	ImGui::Checkbox("MultiMesh", &isVisibleMultiMesh_);
	ImGui::Checkbox("MultiMaterial", &isVisibleMultiMaterial_);
	ImGui::Checkbox("Suzanne", &isVisibleSuzanne_);
	ImGui::Checkbox("Object3d", &isVisibleObject3d_);

	ImGui::End();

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

	if (isVisibleSprite_) {
		ImGui::Begin("Sprite");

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

		ImGui::SeparatorText("textureRect");

		const Vector2& texSize = spriteUVChecker_->GetTextureActualSize();
		const float rectMax = (std::max)(texSize.x, texSize.y);
		ImGui::Checkbox("Use TextureRect", &useSpriteTextureRect_);
		ImGui::DragFloat2("rectLeftTop", &spriteTextureRectLeftTop_.x, 1.0f, 0.0f, rectMax);
		ImGui::DragFloat2("rectSize", &spriteTextureRectSize_.x, 1.0f, 0.0f, rectMax);

		if (useSpriteTextureRect_) {
			spriteUVChecker_->SetTextureRect(spriteTextureRectLeftTop_, spriteTextureRectSize_);
		} else {
			spriteUVChecker_->ResetTextureRect();
		}

		ImGui::End();

	}

	if (isVisiblePlane_) {

		ImGui::Begin("plane");

		ImGui::DragFloat3("Translate", &worldTransformPlane_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformPlane_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformPlane_.scale_.x, 0.1f, -100.0f, 100.0f);

		static Vector2 uvScale = { 1,1 };
		static Vector2 uvTranslate = { 0,0 };
		static float uvRotate = 0;

		ImGui::DragFloat2("UV Scale", &uvScale.x, 0.01f);
		ImGui::DragFloat("UV Rotate", &uvRotate, 0.01f);
		ImGui::DragFloat2("UV Translate", &uvTranslate.x, 0.01f);

		modelPlane_->SetUVTransform(
			uvScale,
			uvRotate,
			uvTranslate);

		ImGui::End();

	}

	if (isVisibleTeapot_) {
		ImGui::Begin("teapot");

		ImGui::DragFloat3("Translate", &worldTransformUtahTeapot_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformUtahTeapot_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformUtahTeapot_.scale_.x, 0.1f, -100.0f, 100.0f);

		static Vector2 uvScale = { 1,1 };
		static Vector2 uvTranslate = { 0,0 };
		static float uvRotate = 0;

		ImGui::DragFloat2("UV Scale", &uvScale.x, 0.01f);
		ImGui::DragFloat("UV Rotate", &uvRotate, 0.01f);
		ImGui::DragFloat2("UV Translate", &uvTranslate.x, 0.01f);

		modelUtahTeapot_->SetUVTransform(
			uvScale,
			uvRotate,
			uvTranslate);

		ImGui::End();
	}

	if (isVisibleBunny_) {
		ImGui::Begin("bunny");

		ImGui::DragFloat3("Translate", &worldTransformStanfordBunny_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformStanfordBunny_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformStanfordBunny_.scale_.x, 0.1f, -100.0f, 100.0f);

		static Vector2 uvScale = { 1,1 };
		static Vector2 uvTranslate = { 0,0 };
		static float uvRotate = 0;

		ImGui::DragFloat2("UV Scale", &uvScale.x, 0.01f);
		ImGui::DragFloat("UV Rotate", &uvRotate, 0.01f);
		ImGui::DragFloat2("UV Translate", &uvTranslate.x, 0.01f);

		modelStanfordBunny_->SetUVTransform(
			uvScale,
			uvRotate,
			uvTranslate);

		ImGui::End();
	}

	if (isVisibleMultiMesh_) {
		ImGui::Begin("multiMesh");

		ImGui::DragFloat3("Translate", &worldTransformMultiMesh_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformMultiMesh_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformMultiMesh_.scale_.x, 0.1f, -100.0f, 100.0f);

		static Vector2 uvScale = { 1,1 };
		static Vector2 uvTranslate = { 0,0 };
		static float uvRotate = 0;

		ImGui::DragFloat2("UV Scale", &uvScale.x, 0.01f);
		ImGui::DragFloat("UV Rotate", &uvRotate, 0.01f);
		ImGui::DragFloat2("UV Translate", &uvTranslate.x, 0.01f);

		modelMultiMesh_->SetUVTransform(
			uvScale,
			uvRotate,
			uvTranslate);

		ImGui::End();
	}

	if (isVisibleMultiMaterial_) {
		ImGui::Begin("multiMaterial");

		ImGui::DragFloat3("Translate", &worldTransformMultiMaterial_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformMultiMaterial_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformMultiMaterial_.scale_.x, 0.1f, -100.0f, 100.0f);

		static Vector2 uvScale = { 1,1 };
		static Vector2 uvTranslate = { 0,0 };
		static float uvRotate = 0;

		ImGui::DragFloat2("UV Scale", &uvScale.x, 0.01f);
		ImGui::DragFloat("UV Rotate", &uvRotate, 0.01f);
		ImGui::DragFloat2("UV Translate", &uvTranslate.x, 0.01f);

		modelMultiMaterial_->SetUVTransform(
			uvScale,
			uvRotate,
			uvTranslate);

		ImGui::End();
	}

	if (isVisibleSuzanne_) {
		ImGui::Begin("Suzanne");

		ImGui::DragFloat3("Translate", &worldTransformSuzanne_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformSuzanne_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformSuzanne_.scale_.x, 0.1f, -100.0f, 100.0f);

		static Vector2 uvScale = { 1,1 };
		static Vector2 uvTranslate = { 0,0 };
		static float uvRotate = 0;

		ImGui::DragFloat2("UV Scale", &uvScale.x, 0.01f);
		ImGui::DragFloat("UV Rotate", &uvRotate, 0.01f);
		ImGui::DragFloat2("UV Translate", &uvTranslate.x, 0.01f);

		modelSuzanne_->SetUVTransform(
			uvScale,
			uvRotate,
			uvTranslate);

		ImGui::End();
	}

	if (isVisibleObject3d_) {
		ImGui::Begin("Object3d");

		ImGui::Text("ModelManager : %d models loaded",
			static_cast<int>(ModelManager::GetInstance()->GetLoadedCount()));

		for (int i = 0; i < kObject3dCount; ++i) {
			ImGui::PushID(i);
			ImGui::SeparatorText(("Object " + std::to_string(i)).c_str());

			// モデルの切り替え (読み込み済みなら ModelManager がそのまま返すのでファイルは読まない)
			if (ImGui::Combo("Model", &objectModelIndex_[i], kObject3dModelFiles, kObject3dModelFileCount)) {
				objects_[i]->SetModel(kObject3dModelFiles[objectModelIndex_[i]]);
			}

			WorldTransform& wt = objects_[i]->GetWorldTransform();
			ImGui::DragFloat3("Translate", &wt.translate_.x, 0.1f, -100.0f, 100.0f);
			ImGui::DragFloat3("Rotate", &wt.rotate_.x, 0.01f, -100.0f, 100.0f);
			ImGui::DragFloat3("Scale", &wt.scale_.x, 0.1f, -100.0f, 100.0f);

			// オブジェクトごとの色 (オフにするとモデルの色に戻る)
			ImGui::Checkbox("Use Color", &objectUseColor_[i]);
			ImGui::ColorEdit4("Color", &objectColor_[i].x);
			if (objectUseColor_[i]) {
				objects_[i]->SetColor(objectColor_[i]);
			} else {
				objects_[i]->ResetColor();
			}

			ImGui::PopID();
		}

		ImGui::End();
	}

	if (isVisibleSphere_) {
		ImGui::Begin("sphere");

		ImGui::DragFloat3("Translate", &worldTransformSphere_.translate_.x, 0.1f, -100.0f, 100.0f);
		ImGui::DragFloat3("Rotate", &worldTransformSphere_.rotate_.x, 0.01f, -100.0f, 100.0f);
		ImGui::DragFloat3("Scale", &worldTransformSphere_.scale_.x, 0.1f, -100.0f, 100.0f);

		ImGui::End();
	}

	ImGui::Begin("Debug Input");

	ImGui::Text("press Space : DebugCamera on/off");
	ImGui::Text("press P Key or GamePad A button : sound play");
	ImGui::Text("press B Blur : on/off");
	ImGui::Text("デバッグカメラ中の操作\n・右クリックしながら、マウス移動で回り込みカメラ\n・マウスホイールでズームイン/アウト\n・ホイールクリックしながらマウス移動で、カメラ移動");

	ImGui::End();

	ImGui::Begin("GamePad Debug");

	ImGui::Text("Connected : %d", Input::GetInstance()->IsGamePadConnected());
	ImGui::Text("A Button Check : %d", Input::GetInstance()->IsGamePadButtonDown(Input::GamePadButton::A));
	ImGui::Text("B Button Check : %d", Input::GetInstance()->IsGamePadButtonDown(Input::GamePadButton::B));
	ImGui::Text("X Button Check : %d", Input::GetInstance()->IsGamePadButtonDown(Input::GamePadButton::X));
	ImGui::Text("Y Button Check : %d", Input::GetInstance()->IsGamePadButtonDown(Input::GamePadButton::Y));
	ImGui::Text("R Stick Check : x = %f , y = %f", Input::GetInstance()->GetRightStickX(),Input::GetInstance()->GetRightStickY());
	ImGui::Text("L Stick Check : x = %f , y = %f", Input::GetInstance()->GetLeftStickX(),Input::GetInstance()->GetLeftStickY());

	ImGui::End();

	ImGui::Begin("Vision");
	ImGui::SliderFloat("visionValue", &camera_->visionValue, 0.1f, 3.0f);
	float sigma = camera_->CalcBlurSigma();
	ImGui::Text("sigma = %.3f", sigma);
	ImGui::End();
#endif
}

void CG2ExamScene::Finalize() {}