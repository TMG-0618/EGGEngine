#pragma once
#include"EGGEngine/Core/EGGEngine.h"
class ResultScene : public IScene {
public:

    ResultScene() = default;
    ~ResultScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:



};


