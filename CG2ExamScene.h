#pragma once
#include"EGGEngine/Core/EGGEngine.h"

class CG2ExamScene : public IScene {
public:
    CG2ExamScene() = default;
    ~CG2ExamScene() override;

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
