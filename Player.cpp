#include "Player.h"
#include<algorithm>
#include"GameScene.h"

using namespace EGGEngine;

Player::~Player() {

}

void Player::Initialize(Model* model,Model* modelBullet,Vector3 pos) {

	assert(model);
	assert(modelBullet);
	model_ = model;
	modelBullet_ = modelBullet;
	input_ = Input::GetInstance();
	worldTransform_.translate_ += pos;
	worldTransform_.Initialize();

	worldTransform_.TransferMatrix();

}

void Player::Update() {

#ifdef _DEBUG

	ImGui::Begin("debug window");

	ImGui::SliderFloat3("player translate", &worldTransform_.translate_.x, -100.0f, 100.0f);

	ImGui::End();

#endif



	 Rotate();

	Move();

	worldTransform_.TransferMatrix();

	Attack();


}

void Player::Draw(Camera& camera) {

	model_->Draw(worldTransform_, camera);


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

		Vector3 localVelocity(0.0f, 0.0f, kBulletSpeed);

		Vector3 worldVelocity = Matrix4x4::TransformNormal(localVelocity, worldTransform_.matWorld_);

		Vector3 forword = {
			worldTransform_.matWorld_.m[2][0],
			worldTransform_.matWorld_.m[2][1],
			worldTransform_.matWorld_.m[2][2]
		};

		Vector3 worldRotation = worldTransform_.rotate_;

		if (worldTransform_.parent_) {
			worldRotation.x = worldTransform_.parent_->rotate_.x;
			worldRotation.y = worldTransform_.parent_->rotate_.y;
			worldRotation.z = worldTransform_.parent_->rotate_.z;
		}


		std::unique_ptr<PlayerBullet> newBullet = std::make_unique<PlayerBullet>();
		newBullet->Initialize(modelBullet_,GetWorldPosition(), worldVelocity,worldRotation);
		gameScene_->AddPlayerBullet(std::move(newBullet));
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

void Player::SetParent(const WorldTransform* parent) {
	worldTransform_.parent_ = parent;
}

Vector3 Player::GetWorldRotation() {
	Vector3 worldRot = worldTransform_.rotate_;
	// 親（レールカメラ）が存在する場合は親の回転も加算する
	if (worldTransform_.parent_) {
		worldRot.x += worldTransform_.parent_->rotate_.x;
		worldRot.y += worldTransform_.parent_->rotate_.y;
		worldRot.z += worldTransform_.parent_->rotate_.z;
	}
	return worldRot;
}