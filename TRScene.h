#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "IScene.h"
class TRScene : public IScene{
public:

    TRScene() = default;
    ~TRScene() override;

    void Initialize() override;
    void Update()     override;
    void Draw()       override;
	void DrawImGui() override;
    void Finalize()   override;

private:
    EGGEngine::Camera* camera_ = nullptr;
    EGGEngine::DebugCamera* debugCamera_ = nullptr;
	EGGEngine::Tetrahedron* tetrahedron_ = nullptr;
	EGGEngine::WorldTransform tetraWorldTransform_;
    DirectionalLight light_;
    bool debugCameraActive_ = false;
};

