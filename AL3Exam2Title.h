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
	void DrawImGui()override;
	void Finalize()override;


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
};

