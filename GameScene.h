#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "IScene.h"
#include "Player.h"
#include"Enemy.h"
#include"Skydome.h"
#include"Ground.h"
#include"RailCameraController.h"
#include<memory>

class GameScene : public IScene {
public:
    GameScene() = default;
    ~GameScene() override;

    void Initialize() override;
    void Update()     override;
    void Draw()       override;
    void Finalize()   override;

    void CheckAllCollision();

private:


    std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;
    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_ = nullptr;
    std::unique_ptr<EGGEngine::RailCameraController> railCameraController_ = nullptr;

    DirectionalLight light_;

    std::unique_ptr<Player> player_ = nullptr;
    EGGEngine::Model* modelPlayer_ = nullptr;
    EGGEngine::Model* modelPlayerBullet_ = nullptr;


    std::unique_ptr<Enemy> enemy_ = nullptr;
    EGGEngine::Model* modelEnemy_ = nullptr;
    EGGEngine::Model* modelEnemyBullet_ = nullptr;

    std::unique_ptr<Skydome> skydome_ = nullptr;
    EGGEngine::Model* modelSkydome_ = nullptr;

    std::unique_ptr<Ground> ground_ = nullptr;
    EGGEngine::Model* modelGround_ = nullptr;


    bool debugCameraActive_ = false;

};