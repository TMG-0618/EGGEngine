#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "IScene.h"
#include "Player.h"

class GameScene : public IScene {
public:
    GameScene() = default;
    ~GameScene() override;

    void Initialize() override;
    void Update()     override;
    void Draw()       override;
	void DrawImGui() override;
    void Finalize()   override;

private:


    EGGEngine::Camera* camera_ = nullptr;
    EGGEngine::DebugCamera* debugCamera_ = nullptr;

    EGGEngine::Model* modelPlayer_ = nullptr;
    DirectionalLight light_;

    Player* player_ = nullptr;

    uint32_t textureHandle_ = 0;

    bool debugCameraActive_ = false;

};