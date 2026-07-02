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

void (Enemy::* Enemy::enemyFuncTable[])() = {
	&Enemy::UpdateApproach,
	&Enemy::UpdateLeave
};

void Enemy::Update() {

	(this->*enemyFuncTable[static_cast<size_t>(phase_)])();


	worldTransform_.TransferMatrix();
}

void Enemy::Draw(EGGEngine::Camera& camera) {
	model_->Draw(worldTransform_, camera, textureHandle_);
}

void Enemy::UpdateApproach() {
	float kMoveSpeed = 0.05f;
	worldTransform_.translate_ += {0.0f, 0.0f, -kMoveSpeed};

	if (worldTransform_.translate_.z <= 0.0f) {
		phase_ = Phase::Leave;
	}
}

void Enemy::UpdateLeave() {
	float kMoveSpeed = 0.05f;
	worldTransform_.translate_ += {kMoveSpeed, kMoveSpeed, 0.0f};
}