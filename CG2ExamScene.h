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

    EGGEngine::Camera* camera_ = nullptr;
    EGGEngine::DebugCamera* debugCamera_ = nullptr;
    DirectionalLight light_;

    std::unique_ptr<EGGEngine::Sprite> sprite_;


    bool debugCameraActive_ = false;

};
