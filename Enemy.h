#pragma once
#include"EGGengine/Core/EGGEngine.h"
class Enemy{

public:

	Enemy() = default;
	~Enemy();

	void Initialize(EGGEngine::Model* model, uint32_t textureHandle);
	void Update();
	void Draw(EGGEngine::Camera& camera);

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;

};

