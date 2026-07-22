#include "EnemyBullet.h"

using namespace EGGEngine;

void EnemyBullet::Initialize(Model* model, const Vector3& position, const Vector3 velocity) {

	assert(model);

	model_ = model;

	textureHandle_ = TextureManager::Load("resources/red8x8.png");

	worldTransform_.Initialize();
	worldTransform_.translate_ = position;
	velocity_ = velocity;

}

void EnemyBullet::Update() {

	if (--deathTimer_ <= 0) {
		isDead_ = true;
	}

	worldTransform_.translate_ += velocity_;

	worldTransform_.TransferMatrix();

}

void EnemyBullet::Draw(Camera& camera) {

	model_->Draw(worldTransform_, camera, textureHandle_);

}

void EnemyBullet::OnCollision() {
	isDead_ = true;
}

Vector3 EnemyBullet::GetWorldPosition() {

	Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];

	return worldPos;

}
