#include "Player.h"

using namespace EGGEngine;

Player::~Player() {

}

void Player::Initialize(Model* model, uint32_t textureHandle) {

	assert(model);
	model_ = model;
	textureHandle_ = textureHandle;

	worldTransform_.Initialize();

	worldTransform_.TransferMatrix();

}

void Player::Update() {

	worldTransform_.TransferMatrix();

}

void Player::Draw(Camera& camera) {
	model_->Draw(worldTransform_, camera, textureHandle_);
}