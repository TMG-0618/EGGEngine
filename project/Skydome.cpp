#include "Skydome.h"

using namespace EGGEngine;

void Skydome::Initialize(Model* model) {
#ifdef EGG_EDITOR
	assert(model);
#endif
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