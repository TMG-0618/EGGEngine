#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "IScene.h"
#include "Player.h"
#include"Enemy.h"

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


    EGGEngine::Camera* camera_ = nullptr;
    EGGEngine::DebugCamera* debugCamera_ = nullptr;

    DirectionalLight light_;

    Player* player_ = nullptr;
    uint32_t playerTextureHandle_ = 0u;
    EGGEngine::Model* modelPlayer_ = nullptr;

    Enemy* enemy_ = nullptr;
    uint32_t enemyTextureHandle_ = 0u;
    EGGEngine::Model* modelEnemy_ = nullptr;

    bool debugCameraActive_ = false;

};