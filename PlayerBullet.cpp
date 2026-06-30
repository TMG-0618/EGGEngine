#include "PlayerBullet.h"

using namespace EGGEngine;

void PlayerBullet::Initialize(Model* model, const Vector3& position, const Vector3 velocity) {

	assert(model);

	model_ = model;

	textureHandle_ = TextureManager::Load("resources/black.png");

	worldTransform_.Initialize();
	worldTransform_.translate_ = position;
	velocity_ = velocity;
}

void PlayerBullet::Update() {

	if (--deathTimer_ <= 0) {
		isDead_ = true;
	}

	worldTransform_.translate_ += velocity_;

	worldTransform_.TransferMatrix();

}

void PlayerBullet::Draw(Camera& camera) {

	model_->Draw(worldTransform_, camera, textureHandle_);

}