#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include"TRDemoPlayer.h"
#include<memory>
class TRScene : public IScene{
public:

    TRScene() = default;
    ~TRScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
	void DrawImGui() override;
    void Finalize()   override;

private:
    std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;
    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_ = nullptr;
    std::unique_ptr<EGGEngine::Model> model_ = nullptr;
    std::unique_ptr<EGGEngine::Light> light_ = nullptr;

    uint32_t textureHandle_ = 0u;
	EGGEngine::WorldTransform worldTransforDemoPlayer_;
    bool debugCameraActive_ = false;

    std::unique_ptr<TRDemoPlayer> demoPlayer_ = nullptr;
};

