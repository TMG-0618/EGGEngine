#include "Player.h"
#include<algorithm>

using namespace EGGEngine;

Player::~Player() {

}

void Player::Initialize(Model* model, uint32_t textureHandle) {

	assert(model);
	model_ = model;
	textureHandle_ = textureHandle;
	input_ = Input::GetInstance();

	worldTransform_.Initialize();

	worldTransform_.TransferMatrix();

}

void Player::Update() {

#ifdef _DEBUG

	ImGui::Begin(" ");

	ImGui::SliderFloat3("player translate", &worldTransform_.translate_.x,-100.0f,100.0f);

	ImGui::End();

#endif
	Vector3 move = { 0,0,0 };

	const float kCharacterSpeed = 0.2f;

	if (input_->IsKeyDown(DIK_LEFT)) {
		move.x -= kCharacterSpeed;
	} else if (input_->IsKeyDown(DIK_RIGHT)) {
		move.x += kCharacterSpeed;
	}

	if (input_->IsKeyDown(DIK_DOWN)) {
		move.y -= kCharacterSpeed;
	} else if (input_->IsKeyDown(DIK_UP)) {
		move.y += kCharacterSpeed;
	}

	worldTransform_.translate_ = Vector3::Add(worldTransform_.translate_, move);

	const float kMoveLimitX = 19.0f;
	const float kMoveLimitY = 10.0f;

	worldTransform_.translate_.x = std::clamp(worldTransform_.translate_.x, -kMoveLimitX, kMoveLimitX);
	worldTransform_.translate_.y = std::clamp(worldTransform_.translate_.y, -kMoveLimitY, kMoveLimitY);



	worldTransform_.TransferMatrix();

}

void Player::Draw(Camera& camera) {
	model_->Draw(worldTransform_, camera, textureHandle_);
}