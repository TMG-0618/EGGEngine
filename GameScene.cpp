#include "GameScene.h"

using namespace EGGEngine;
GameScene::~GameScene() {

}

void GameScene::Initialize() {
	camera_ = std::make_unique<Camera>();
	camera_->Initialize();
	camera_->translate = { 0.0f,0.0f,-10.0f };

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();

	light_ = std::make_unique<Light>();
}

void GameScene::Update(float time) {

}

void GameScene::Draw() {

}

void GameScene::DrawImGui() {

}

void GameScene::Finalize() {

}