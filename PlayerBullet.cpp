#include "PlayerBullet.h"

using namespace EGGEngine;

void PlayerBullet::Initialize(Model* model, const Vector3& position, const Vector3 velocity, const Vector3& radianAngle) {

	assert(model);

	model_ = model;

	worldTransform_.Initialize();
	worldTransform_.translate_ = position;
	worldTransform_.rotate_ = radianAngle;
	velocity_ = velocity;
}

void PlayerBullet::Update() {

	if (--deathTimer_ <= 0) {
		isDead_ = true;
	}

	worldTransform_.translate_ += velocity_;

	worldTransform_.TransferMatrix();

}

void PlayerBullet::Draw(Camera& camera, Light& light) {

	model_->Draw(worldTransform_, camera,light);

}

void PlayerBullet::OnCollision() {
	isDead_ = true;
}

Vector3 PlayerBullet::GetWorldPosition() {

	Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];

	return worldPos;

}
