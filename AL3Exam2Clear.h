#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include"Skydome.h"
#include<memory>
class AL3Exam2Clear : public IScene
{

public:
	AL3Exam2Clear() = default;
	~AL3Exam2Clear() override;

	void Initialize() override;
	void Update() override;
	void Draw() override;
	void DrawImGui()override;
	void Finalize()override;


private:

	std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;
	std::unique_ptr<EGGEngine::Light> light_ = nullptr;


	EGGEngine::Model* modelGameClear_ = nullptr;
	EGGEngine::WorldTransform worldTransformGameClear_{};

	std::unique_ptr<Skydome> skydome_ = nullptr;
	EGGEngine::Model* skydomeModel_ = nullptr;
	EGGEngine::WorldTransform worldTransformSkydome_{};
};
