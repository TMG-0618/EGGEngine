#pragma once
#include"EGGEngine/Core/EGGEngine.h"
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
};

