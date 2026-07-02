#pragma once
#include "EGGEngine/Core/EGGEngine.h"
#include "IScene.h"

class CG3Scene : public IScene {
public:
    CG3Scene() = default;
    ~CG3Scene() override;

    void Initialize() override;
    void Update()     override;
    void Draw()       override;
	void DrawImGui() override;
    void Finalize()   override;

private:

    EGGEngine::Camera* camera_ = nullptr;

    EGGEngine::DebugCamera* debugCamera_ = nullptr;

    DirectionalLight light_;
    EGGEngine::Tetrahedron* tetra_ = nullptr;
    EGGEngine::WorldTransform tetraWorldTransform_;

    bool debugCameraActive_ = false;
};

