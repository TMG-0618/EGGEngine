#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include<memory>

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

    std::unique_ptr<EGGEngine::Camera> camera_;
    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_;
    DirectionalLight light_;

    std::unique_ptr<EGGEngine::Sprite> sprite_;
    std::unique_ptr<EGGEngine::Model> modelPlane_;

    bool debugCameraActive_ = false;

};
