#include "AL3ActionXY2D.h"

AL3ActionXY2D::~AL3ActionXY2D() {
}

void AL3ActionXY2D::Initialize() {
	camera_ = std::make_unique<EGGEngine::Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f, 0.0f, -20.0f };
	debugCamera_ = std::make_unique<EGGEngine::DebugCamera>();
	debugCamera_->Initialize();
	light_ = std::make_unique<EGGEngine::Light>();
	light_->Initialize();
}

void AL3ActionXY2D::Update(float time) {
	time;
}

void AL3ActionXY2D::Draw() {

}

void AL3ActionXY2D::DrawImGui() {

}

void AL3ActionXY2D::Finalize() {

}