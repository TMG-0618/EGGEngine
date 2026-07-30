#include "Ground.h"

using namespace EGGEngine;

void Ground::Initialize(Model* model) {
	assert(model);
	model_ = model;
	worldTransform_.Initialize();
	worldTransform_.translate_.y = -20.0f;
	worldTransform_.TransferMatrix();
}

void Ground::Update() {

	worldTransform_.TransferMatrix();

}

void Ground::Draw(Camera& camera, Light& light) {

	model_->Draw(worldTransform_, camera,light);

}