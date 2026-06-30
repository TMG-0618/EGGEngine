#include "PlayerBullet.h"

using namespace EGGEngine;

void PlayerBullet::Initialize(Model* model, const Vector3& position) {

	assert(model);

	model_ = model;

	textureHandle_ = TextureManager::Load("resources/black.png");

	worldTransform_.Initialize();
	worldTransform_.translate_ = position;
}

void PlayerBullet::Update() {

	worldTransform_.TransferMatrix();

}

void PlayerBullet::Draw(Camera& camera) {

	model_->Draw(worldTransform_, camera, textureHandle_);

}