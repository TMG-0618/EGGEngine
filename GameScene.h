#pragma once
#include"EGGEngine/Core/EGGEngine.h"
class GameScene : public IScene{
public:

    GameScene() = default;
    ~GameScene() override;

    void Initialize() override;
    void Update(float time)     override;
    void Draw()       override;
    void DrawImGui() override;
    void Finalize()   override;

private:



};

