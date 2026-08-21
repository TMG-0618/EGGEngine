#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include "AL3Exam2Player.h"
#include<memory>
class AL3Exam2 : public IScene
{
public:
    AL3Exam2() = default;
    ~AL3Exam2() override;

    void Initialize() override;
    void Update() override;
    void Draw() override;
    void DrawImGui()override;
    void Finalize()override;

private:

    std::unique_ptr<EGGEngine::Camera> camera_;
    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_;

    std::unique_ptr<EGGEngine::Light> light_;
    Vector3 lightDirection_{};
    Vector4 lightColor_{};
    float lightIntensity_ = 1.0f;
    EGGEngine::LightingMode lightingMode_ = EGGEngine::LightingMode::kHalfLambert;

	EGGEngine::TileMap* tileMap_ = nullptr;

	EGGEngine::Model* model_ = nullptr;
    EGGEngine::WorldTransform worldTransform_;

    bool debugCameraActive_ = false;

    AL3Exam2Player player_;
    uint32_t textureHandlePlayer_ = 0;
};


