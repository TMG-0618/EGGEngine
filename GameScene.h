#pragma once
#include "EGGEngine.h"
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

    EGGEngine::Model* model2_ = nullptr;
	EGGEngine::WorldTransform worldTransform2_;

    EGGEngine::WorldTransform  worldTransform_;
    DirectionalLight           light_;
};