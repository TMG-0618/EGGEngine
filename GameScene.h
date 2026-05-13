#pragma once
#include "MyEngine.h"
#include "Camera.h"
#include "Model.h"

class GameScene {
public:
	void Initialize(MyEngine* engine);
	void Update();
	void Draw();
	void Finalize();

private:
	MyEngine* engine_ = nullptr;

	Camera camera_;
	Model  model_;

	Transform  transform_;
	DirectionalLight light_;
};

