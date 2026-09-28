#pragma once
#include "EGGEngine/Core/EGGEngine.h"

class TestScene : public IScene {
public:
    TestScene() = default;
    ~TestScene() override;

    void Initialize() override;
    void Update()     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:

    EGGEngine::Camera* camera_ = nullptr;

    EGGEngine::DebugCamera* debugCamera_ = nullptr;

    //light
    EGGEngine::Light* light_ = nullptr;
    Vector4 lightColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
    float lightIntensity_ = 1.0f;
    Vector3 lightDirection_ = { 0.0f, -1.0f, 0.0f };

    //plane
    EGGEngine::Model* model_ = nullptr;
    EGGEngine::WorldTransform modelWorldTransform_;
    EGGEngine::Model::BlendMode modelBlendMode_ = EGGEngine::Model::BlendMode::kNormal;
    Vector4 modelColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };



    bool debugCameraActive_ = false;
};

