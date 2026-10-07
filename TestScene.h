#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "EGGEngine/Core/Random.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"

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
    EGGEngine::DebugCamera::Mode debugCameraMode_ = EGGEngine::DebugCamera::Mode::Blender;

    //light
    std::unique_ptr<EGGEngine::Light> light_;
    Vector4 lightColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
    float lightIntensity_ = 1.0f;
    Vector3 lightDirection_ = { 0.0f, -1.0f, 0.0f };

    // シーンに配置するモデル(データ駆動)
    static constexpr const char* kSceneFile = "resources/scenes/Test.json";
    EGGEngine::SceneData sceneData_;
    EGGEngine::SceneObjectManager sceneObjects_;

    //Particle
    std::unique_ptr<EGGEngine::Particle> particle_;
    Vector4 particleColor_{ 1.0f,1.0f,1.0f,1.0f };

    bool debugCameraActive_ = false;
};