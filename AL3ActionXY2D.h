#pragma once
#include"EGGEngine/Core/EGGEngine.h"
class AL3ActionXY2D : public IScene{

public:

	AL3ActionXY2D() = default;
	~AL3ActionXY2D() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:

    std::unique_ptr<EGGEngine::Camera> camera_ = nullptr;

    std::unique_ptr<EGGEngine::DebugCamera> debugCamera_ = nullptr;

    //light
    std::unique_ptr<EGGEngine::Light> light_ = nullptr;

};

