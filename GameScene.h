#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"Player.h"

class GameScene : public IScene{
public:

    GameScene() = default;
    ~GameScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:

    std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;

    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_ = nullptr;

    //light
    std::unique_ptr<EGGEngine::Light> light_ = nullptr;

    std::unique_ptr<Player> player_ = nullptr;

    bool debugCameraActive_ = false;
};

