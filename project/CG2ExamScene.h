#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include<memory>
class CG2ExamScene : public IScene {
public:
    CG2ExamScene() = default;
    ~CG2ExamScene() override;

    void Initialize() override;
    void Update(float time)     override;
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
    std::unique_ptr<EGGEngine::Sprite> spriteUVChecker_ = nullptr;
    uint32_t textureHandleUVChecker_ = 0u;
    Vector2  spritePosition_{};
    Vector2 spriteAnchorPoint_{};
    float spriteRotate_;
    Vector2 spriteScale_{};
    Vector2 uvTranslate_{};
    Vector2 uvScale_ = { 1.0f,1.0 };
    float uvRotate_= 0.0f;
    // 切り取り範囲 (テクスチャのピクセル)
    bool useSpriteTextureRect_ = false;
    Vector2 spriteTextureRectLeftTop_ = { 0.0f, 0.0f };
    Vector2 spriteTextureRectSize_ = { 256.0f, 256.0f };
    bool isVisibleSprite_ = true;

    std::unique_ptr<EGGEngine::Model> modelPlane_ = nullptr;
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
    std::unique_ptr<EGGEngine::Model> modelUtahTeapot_ = nullptr;
    EGGEngine::WorldTransform worldTransformUtahTeapot_;


    //StanfordBunny
    std::unique_ptr<EGGEngine::Model> modelStanfordBunny_ = nullptr;
    EGGEngine::WorldTransform worldTransformStanfordBunny_;

    //MultiMesh
    std::unique_ptr<EGGEngine::Model> modelMultiMesh_ = nullptr;
    EGGEngine::WorldTransform worldTransformMultiMesh_;

    //MultiMaterial
    std::unique_ptr<EGGEngine::Model> modelMultiMaterial_ = nullptr;
    EGGEngine::WorldTransform worldTransformMultiMaterial_;

    //スザンヌ
    std::unique_ptr<EGGEngine::Model> modelSuzanne_ = nullptr;
    EGGEngine::WorldTransform worldTransformSuzanne_;

    //Blur
    bool isBlurOn_ = false;
    std::unique_ptr<EGGEngine::PostEffect> postEffect_ = nullptr;

    // 描画ON/OFF
    bool isVisiblePlane_ = true;
    bool isVisibleSphere_ = true;
    bool isVisibleTeapot_ = true;
    bool isVisibleBunny_ = true;
    bool isVisibleMultiMesh_ = true;
    bool isVisibleMultiMaterial_ = true;
    bool isVisibleSuzanne_ = true;
};
