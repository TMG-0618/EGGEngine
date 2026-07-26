#include "Enemy.h"
#include"Player.h"
#include"GameScene.h"
#include<cassert>
#include<memory>

using namespace EGGEngine;

Enemy::~Enemy() {

}

void Enemy::Initialize(Model* model,Model* modelBullet, const Vector3& pos) {
	assert(model);
	assert(modelBullet);
	model_ = model;
	modelBullet_ = modelBullet;
	worldTransform_.Initialize();
	worldTransform_.translate_ = pos;
	worldTransform_.TransferMatrix();
	isDead_ = false;
	InitializeApproach();
}

void (Enemy::* Enemy::enemyFuncTable[])() = {
	&Enemy::UpdateApproach,
	&Enemy::UpdateLeave
};

void Enemy::Update() {

#ifdef _DEBUG

	ImGui::Begin("enemy window");

	ImGui::Text("fireTimer_ = %d", fireTimer_);

	ImGui::End();

#endif

	(this->*enemyFuncTable[static_cast<size_t>(phase_)])();



	worldTransform_.TransferMatrix();
}

void Enemy::Draw(EGGEngine::Camera& camera) {
	model_->Draw(worldTransform_, camera);
}

void Enemy::InitializeApproach() {

	fireTimer_ = kFireInterval;

}

void Enemy::UpdateApproach() {

	fireTimer_--;

	if (fireTimer_ <= 0) {
		Fire();

		fireTimer_ = kFireInterval;
	}

	float kMoveSpeed = 0.05f;
	worldTransform_.translate_ += {0.0f, 0.0f, -kMoveSpeed};

	if (worldTransform_.translate_.z <= player_->GetWorldPosition().z) {
		phase_ = Phase::Leave;
	}
}

void Enemy::UpdateLeave() {
	float kMoveSpeed = 0.05f;
	worldTransform_.translate_ += {kMoveSpeed, kMoveSpeed, 0.0f};
}

void Enemy::Fire() {

	assert(player_);

	const float kBulletSpeed = 1.0f;

	Vector3 targetPos = player_->GetWorldPosition();
	Vector3 c = targetPos - worldTransform_.translate_;

	Vector3 velocity = kBulletSpeed * Vector3::Normalize(c);

	std::unique_ptr<EnemyBullet> newBullet = std::make_unique<EnemyBullet>();
	newBullet->Initialize(modelBullet_, worldTransform_.translate_, velocity);
	gameScene_->AddEnemyBullet(std::move(newBullet));
}

Vector3 Enemy::GetWorldPosition() {
	Vector3 worldPos;

	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];

	return worldPos;
}

void Enemy::OnCollision() {
	isDead_ = true;
}