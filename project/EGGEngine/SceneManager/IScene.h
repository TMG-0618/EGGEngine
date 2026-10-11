#pragma once

// 全シーンの基底クラス

class IScene {
public:
    virtual ~IScene() = default;

    virtual void Initialize() = 0;
    virtual void Update(float time) = 0;
    virtual void Draw() = 0;
    virtual void DrawImGui() {};
    virtual void Finalize() = 0;
};