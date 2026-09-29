#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "EGGEngine/Particle/Particle.h"
#include"EGGEngine/Core/Random.h"

class TestScene : public IScene {
public:
    TestScene() = default;
    ~TestScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:

    std::unique_ptr<EGGEngine::Camera> camera_;

    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_;

    //light
    std::unique_ptr<EGGEngine::Light> light_;
    Vector4 lightColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
    float lightIntensity_ = 1.0f;
    Vector3 lightDirection_ = { 0.0f, -1.0f, 0.0f };

    //plane
    std::unique_ptr<EGGEngine::Model> model_;
    EGGEngine::WorldTransform modelWorldTransform_;
    EGGEngine::Model::BlendMode modelBlendMode_ = EGGEngine::Model::BlendMode::kNormal;
    Vector4 modelColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
    
    //Particle
    std::unique_ptr<EGGEngine::Particle> particle_;
    Vector4 particleColor_{1.0f,1.0f,1.0f,1.0f};

    bool debugCameraActive_ = false;
};

