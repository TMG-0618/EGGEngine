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

    EGGEngine::WorldTransform  worldTransform_;
    DirectionalLight           light_;

    EGGEngine::DebugCamera* debugCamera_ = nullptr;
};