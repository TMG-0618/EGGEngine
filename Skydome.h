#pragma once
#include"EGGEngine/Core/EGGEngine.h"
class Skydome{

private:

	EGGEngine::Model* model_ = nullptr;
	EGGEngine::WorldTransform worldTransform_;

public:

	Skydome() = default;
	~Skydome() = default;

	void Initialize(EGGEngine::Model* model);
	void Update();
	void Draw(EGGEngine::Camera& camera, EGGEngine::Light& light);

};

