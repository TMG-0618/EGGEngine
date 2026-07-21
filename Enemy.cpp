#include "Enemy.h"
#include<cassert>

Enemy::~Enemy() {
	for (EnemyBullet* bullet : bullets_) {
		delete bullet;
	}
}

void Enemy::Initialize(EGGEngine::Model* model, uint32_t textureHandle) {
	assert(model);
	model_ = model;
	textureHandle_ = textureHandle;
	worldTransform_.Initialize();
	worldTransform_.translate_ = { 0.0f,1.0f,40.0f };
	worldTransform_.TransferMatrix();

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

	bullets_.remove_if([](EnemyBullet* bullet) {
		if (bullet->IsDead()) {
			delete bullet;
			return true;
		}
		return false;
		});

	for (EnemyBullet* bullet : bullets_) {
		bullet->Update();
	}

	worldTransform_.TransferMatrix();
}

void Enemy::Draw(EGGEngine::Camera& camera) {
	model_->Draw(worldTransform_, camera, textureHandle_);
	for (EnemyBullet* bullet : bullets_) {
		bullet->Draw(camera);
	}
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

	if (worldTransform_.translate_.z <= 0.0f) {
		phase_ = Phase::Leave;
	}
}

void Enemy::UpdateLeave() {
	float kMoveSpeed = 0.05f;
	worldTransform_.translate_ += {kMoveSpeed, kMoveSpeed, 0.0f};
}

void Enemy::Fire() {
	const float kBulletSpeed = -1.0f;
	Vector3 velocity(0, 0, kBulletSpeed);

	velocity = Matrix4x4::TransformNormal(velocity, worldTransform_.matWorld_);

	EnemyBullet* newBullet = new EnemyBullet();
	newBullet->Initialize(model_, worldTransform_.translate_, velocity);
	bullets_.push_back(newBullet);
}