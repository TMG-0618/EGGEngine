#pragma once
#include"EGGEngine/Core/EGGEngine.h"
class TitleScene : public IScene {
public:

    TitleScene() = default;
    ~TitleScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:



};


