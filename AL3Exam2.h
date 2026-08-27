#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include "AL3Exam2Player.h"
#include"Skydome.h"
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

    void UpdateGameplayCamera();

private:

    std::unique_ptr<EGGEngine::Camera> camera_;
    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_;
    std::unique_ptr<EGGEngine::Light> light_;
    Vector3 lightDirection_{};
    Vector4 lightColor_{};
    float lightIntensity_ = 1.0f;
    EGGEngine::LightingMode lightingMode_ = EGGEngine::LightingMode::kHalfLambert;

	EGGEngine::TileMap* tileMap_ = nullptr;

    bool debugCameraActive_ = false;
    
    std::unique_ptr<Skydome> skydome_;
	EGGEngine::Model* skydomeModel_ = nullptr;

    AL3Exam2Player player_;
    uint32_t textureHandlePlayer_ = 0;

    // カメラ追従
    float cameraFollowX_ = 0.0f;

    // プレイヤーがこの範囲を超えたらカメラが動く
    float cameraDeadZoneLeft_ = 3.0f;
    float cameraDeadZoneRight_ = 3.0f;

    // カメラの追従速度
    float cameraFollowSpeed_ = 5.0f;

    Vector3 respawnPosition_;

    EGGEngine::Model* modelTutorialText_ = nullptr;
    EGGEngine::WorldTransform worldTransformTutorialText_;

    uint32_t textureHandleBlack_ = 0u;
    EGGEngine::Sprite* spriteBlack_ = nullptr;

    // ==========================================
    // フェード
    // ==========================================

    enum class FadeState {
        FadeIn,
        None,
        FadeOut
    };

    FadeState fadeState_ = FadeState::FadeIn;

    float fadeAlpha_ = 1.0f;

    // 1秒でフェードする
    float fadeSpeed_ = 1.0f;
};


