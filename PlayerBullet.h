#pragma once
#include"EGGEngine/Core/EGGEngine.h"

class PlayerBullet{

public:
	PlayerBullet() = default;
	~PlayerBullet() = default;

	void Initialize(EGGEngine::Model* model, const Vector3& position);

	void Update();

	void Draw(EGGEngine::Camera& camera);

private:

	EGGEngine::WorldTransform worldTransform_;
	EGGEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;


};

