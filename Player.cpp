#include "Player.h"
#include<algorithm>

using namespace EGGEngine;

Player::~Player() {
	for (PlayerBullet* bullet : bullets_) {
		delete bullet;
	}
}

void Player::Initialize(Model* model,Model* modelBullet) {

	assert(model);
	assert(modelBullet);
	model_ = model;
	modelBullet_ = modelBullet;
	input_ = Input::GetInstance();

	worldTransform_.Initialize();

	worldTransform_.TransferMatrix();

}

void Player::Update() {

#ifdef _DEBUG

	ImGui::Begin("debug window");

	ImGui::SliderFloat3("player translate", &worldTransform_.translate_.x, -100.0f, 100.0f);

	ImGui::End();

#endif

	bullets_.remove_if([](PlayerBullet* bullet) {
		if (bullet->IsDead()) {
			delete bullet;
			return true;
		}
		return false;
	});

	 Rotate();

	Move();

	Attack();

	for (PlayerBullet* bullet : bullets_) {
		bullet->Update();
	}

	worldTransform_.TransferMatrix();
}

void Player::Draw(Camera& camera) {
	model_->Draw(worldTransform_, camera);
	for (PlayerBullet* bullet : bullets_) {
		bullet->Draw(camera);
	}


}

void Player::Rotate() {

	const float kRotSpeed = 0.02f;

	if (input_->IsKeyDown(DIK_A)) {
		worldTransform_.rotate_.y -= kRotSpeed;
	} else if (input_->IsKeyDown(DIK_D)) {
		worldTransform_.rotate_.y += kRotSpeed;

	}

}

void Player::Move() {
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
}

void Player::Attack() {

	if (input_->IsKeyTriggered(DIK_SPACE)) {

		const float kBulletSpeed = 1.0f;
		Vector3 velocity(0, 0, kBulletSpeed);

		velocity = Matrix4x4::TransformNormal(velocity, worldTransform_.matWorld_);

		PlayerBullet* newBullet = new PlayerBullet();
		newBullet->Initialize(modelBullet_, worldTransform_.translate_, velocity);
		bullets_.push_back(newBullet);
	}
}

Vector3 Player::GetWorldPosition() {
	Vector3 worldPos;

	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];

	return worldPos;
}

void Player::OnCollision() {

}