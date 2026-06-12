#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "IScene.h"

class GameScene : public IScene {
public:
    GameScene() = default;
    ~GameScene() override;

    void Initialize() override;
    void Update()     override;
    void Draw()       override;
    void Finalize()   override;

private:


    EGGEngine::Camera* camera_ = nullptr;

    EGGEngine::DebugCamera* debugCamera_ = nullptr;

    DirectionalLight light_;
    EGGEngine::Tetrahedron* tetra_ = nullptr;
    EGGEngine::WorldTransform tetraWorldTransform_;

    bool debugCameraActive_ = false;

};