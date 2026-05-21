#pragma once
#include "EGGEngine.h"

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
	EGGEngine::Triangle* triangle_ = nullptr;

	Vector3 triangleP0_ = { -0.5f, -0.5f, -1.0f };
	Vector3 triangleP1_ = { 0.0f, 0.5f, -1.0f };
	Vector3 triangleP2_ = { 0.5f, -0.5f, -1.0f };

    EGGEngine::WorldTransform worldTransform_;

    DirectionalLight          light_;

    EGGEngine::DebugCamera* debugCamera_ = nullptr;
};