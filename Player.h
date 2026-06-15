#pragma once
#include"EGGEngine/Core/EGGEngine.h"
class Player{

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::Input* input_ = nullptr;

	uint32_t textureHandle_ = 0u;

public:

	Player() = default;
	~Player();

	void Initialize(EGGEngine::Model* model, uint32_t textureHandle);
	void Update();
	void Draw(EGGEngine::Camera& camera);

};

