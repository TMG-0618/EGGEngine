#pragma once
#include "EGGEngine/Core/EGGEngine.h"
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
	EGGEngine::Triangle* triangle_ = nullptr;
    EGGEngine::Triangle* triangle2_ = nullptr;
    EGGEngine::Sprite* sprite_ = nullptr;

    EGGEngine::PostEffect* postEffect_ = nullptr;
    EGGEngine::Model* modelEyeGrass_ = nullptr;
    Vector3 eyeGrassPosition_{};

    EGGEngine::Tetrahedron* tetra_ = nullptr;

    Vector3 trianglePoint_[3] = {};
    EyeGrass* eyeGrass_ = nullptr;
    
    EGGEngine::WorldTransform worldTransform_;
	EGGEngine::WorldTransform triangleWorldTransform_;
	EGGEngine::WorldTransform triangle2WorldTransform_;
	EGGEngine::WorldTransform tetraWorldTransform_;

    DirectionalLight          light_;

    EGGEngine::DebugCamera* debugCamera_ = nullptr;
};