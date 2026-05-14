#pragma once
#include "MyEngine.h"
#include "Camera.h"
#include "Model.h"

class GameScene {
public:
	GameScene();
	~GameScene();

	void Initialize();
	void Update();
	void Draw();
	void Finalize();

private:


	EGGEngine::Camera* camera_;
	EGGEngine::Model*  model_;

	EGGEngine::WorldTransform  worldTransform_;
	DirectionalLight light_;
};

