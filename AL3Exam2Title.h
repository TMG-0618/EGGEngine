#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"Skydome.h"
#include<memory>

class AL3Exam2Title : public IScene
{

public:
	AL3Exam2Title() = default;
	~AL3Exam2Title() override;

	void Initialize() override;
	void Update() override;
	void Draw() override;
	void DrawImGui() override;
	void Finalize() override;


private:

	std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;
	std::unique_ptr<EGGEngine::Light> light_ = nullptr;

	EGGEngine::Model* modelTitleDash_ = nullptr;
	EGGEngine::WorldTransform worldTransformTitleDash_{};

	EGGEngine::Model* modelTitleBI_ = nullptr;
	EGGEngine::WorldTransform worldTransformTitleBI_{};

	EGGEngine::Model* modelPressStart_ = nullptr;
	EGGEngine::WorldTransform worldTransformPressStart_{};

	std::unique_ptr<Skydome> skydome_ = nullptr;
	EGGEngine::Model* skydomeModel_ = nullptr;
	EGGEngine::WorldTransform worldTransformSkydome_{};

	uint32_t textureHandleBlack_ = 0u;
	EGGEngine::Sprite* spriteBlack_ = nullptr;

	EGGEngine::Model* playerModel_ = nullptr;
	EGGEngine::WorldTransform worldTransformPlayerModel_;

	// ==========================================
	// プレイヤー演出
	// ==========================================

	enum class PlayerMoveState
	{
		Stop,
		Dash
	};

	PlayerMoveState playerMoveState_ =
		PlayerMoveState::Stop;

	// 四隅
	Vector3 playerCorners_[4] =
	{
		{ -3.5f,  1.6f, 1.0f }, // 左上
		{  3.5f,  1.6f, 1.0f }, // 右上
		{  3.5f, -1.6f, 1.0f }, // 右下
		{ -3.5f, -1.6f, 1.0f }  // 左下
	};

	// 現在向かっている角
	int playerTargetCorner_ = 1;

	// ダッシュ速度
	float playerDashSpeed_ = 0.6f;

	// ダッシュの減速
	float playerDashDeceleration_ = 0.03f;

	// ダッシュ終了速度
	float playerDashEndSpeed_ = 0.01f;

	// 角で止まっている時間
	int playerStopFrame_ = 20;

	// 現在の停止フレーム
	int playerStopFrameCount_ = 0;

	// 現在のダッシュ速度
	float playerCurrentDashSpeed_ = 0.0f;

	// ダッシュ中の回転速度
	float playerRotationSpeed_ = 0.0f;

	// 回転角
	float playerRotationZ_ = 0.0f;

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