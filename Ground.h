#pragma once
#include"EGGEngine/Core/EGGEngine.h"

class Ground
{

public:

	Ground() = default;
	~Ground() = default;

	void Initialize(EGGEngine::Model* model);
	void Update();
	void Draw(EGGEngine::Camera& camera);

private:

	EGGEngine::Model* model_ = nullptr;
	EGGEngine::WorldTransform worldTransform_;
};

