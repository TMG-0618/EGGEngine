#include "Skydome.h"

using namespace EGGEngine;

void Skydome::Initialize(Model* model) {

	assert(model);

	model_ = model;

	worldTransform_.Initialize();

	worldTransform_.TransferMatrix();
}


void Skydome::Update() {

	worldTransform_.TransferMatrix();

}


void Skydome::Draw(Camera& camera, Light& light) {
	model_->Draw(worldTransform_, camera,light);
}