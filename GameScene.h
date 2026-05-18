#pragma once
#include "MyEngine.h"
#include "PostEffect.h"
#include"EyeGrass.h"

class GameScene {
public:
    GameScene();
    ~GameScene();

    void Initialize();
    void Update();
    void Draw();
    void Finalize();

private:
    EGGEngine::Camera* camera_ = nullptr;
    EGGEngine::Model* model_ = nullptr;
    PostEffect* postEffect_ = nullptr;

    EGGEngine::Model* modelEyeGrass_ = nullptr;
	EyeGrass* eyeGrass_ = nullptr;
	Vector3 eyeGrassPosition_ = { 0.0f, 0.0f, 0.0f };


    EGGEngine::WorldTransform  worldTransform_;
    DirectionalLight           light_;
};