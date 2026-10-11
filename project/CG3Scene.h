#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "EGGEngine/Core/Random.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"
class CG3Scene : public IScene {
public:
    CG3Scene() = default;
    ~CG3Scene() override;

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
	Vector4 lightColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	float lightIntensity_ = 1.0f;
	Vector3 lightDirection_ = { 0.0f, -1.0f, 0.0f };

    //plane
    std::unique_ptr<EGGEngine::Model> model_ = nullptr;
    EGGEngine::WorldTransform modelWorldTransform_;
	EGGEngine::Model::BlendMode modelBlendMode_ = EGGEngine::Model::BlendMode::kNormal;
	Vector4 modelColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };

    std::unique_ptr<EGGEngine::Particle> particle_;
    Vector4 particleColor_{ 1.0f,1.0f,1.0f,1.0f };

    bool debugCameraActive_ = false;

    // シーンに配置するモデル(データ駆動)
    static constexpr const char* kSceneFile = "resources/scenes/CG3.json";
    EGGEngine::SceneData sceneData_;
    EGGEngine::SceneObjectManager sceneObjects_;
};

