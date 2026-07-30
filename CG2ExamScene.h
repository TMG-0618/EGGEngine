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


    bool debugCameraActive_ = false;

    ///================================
    /// 必須条件用
    ///================================
    EGGEngine::Sprite* spriteUVChecker_ = nullptr;
    uint32_t textureHandleUVChecker_ = 0u;
    Vector2  spritePosition_{};
    Vector2 spriteAnchorPoint_{};
    float spriteRotate_;
    Vector2 spriteScale_{};
    Vector2 uvTranslate_{};
    Vector2 uvScale_ = { 1.0f,1.0 };
    float uvRotate_= 0.0f;
    uint32_t isVisibleSprite_ = true;

    EGGEngine::Model* modelPlane_ = nullptr;
    EGGEngine::WorldTransform worldTransformPlane_;


    ///================================
    //加点要件用
    ///================================

    //球の描画
    std::unique_ptr<EGGEngine::Sphere> sphere_;
    EGGEngine::WorldTransform worldTransformSphere_;

    //lighting
    std::unique_ptr < EGGEngine::Light> light_;
    Vector3 lightDirection_{};
    Vector4 lightColor_{};
    float lightIntensity_ = 1.0f; 
    EGGEngine::LightingMode lightingMode_ = EGGEngine::LightingMode::kHalfLambert;

    //UtahTeapot
    EGGEngine::Model* modelUtahTeapot_ = nullptr;
    EGGEngine::WorldTransform worldTransformUtahTeapot_;
};
