#include "Enemy.h"
#include<cassert>

Enemy::~Enemy() {

}

void Enemy::Initialize(EGGEngine::Model* model, uint32_t textureHandle) {
	assert(model);
	model_ = model;
	textureHandle_ = textureHandle;
	worldTransform_.Initialize();
	worldTransform_.translate_ = { 0.0f,1.0f,40.0f };
	worldTransform_.TransferMatrix();
}

void Enemy::Update() {

	ImGui::Begin("enemy");

	ImGui::SliderFloat("Translate z", &worldTransform_.translate_.z,-100.0f,100.0f);

	ImGui::End();

	float kMoveSpeed = 0.2f;
	worldTransform_.translate_ += {0.0f, 0.0f, -kMoveSpeed};

	worldTransform_.TransferMatrix();
}

void Enemy::Draw(EGGEngine::Camera& camera) {
	model_->Draw(worldTransform_, camera, textureHandle_);
}