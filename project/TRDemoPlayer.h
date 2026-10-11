#pragma once
#include <string>
#include "EGGEngine/FightCharacter/FightCharacter.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/HitBoxDebugRenderer/HitBoxDebugRenderer.h"

class TRDemoPlayer
{
public:
    TRDemoPlayer() = default;
    ~TRDemoPlayer();

    void Initialize(const std::string& characterJsonPath);
    void Update();
    void Draw(const EGGEngine::Camera& camera, const EGGEngine::Light& light);

    void DrawHitboxDebug(const EGGEngine::Camera& camera, const EGGEngine::Light& light);
    void ToggleHitboxDebug() { showHitboxDebug_ = !showHitboxDebug_; }
    bool IsHitboxDebugEnabled() const { return showHitboxDebug_; }

private:
    void HandleInput();
    void HandleMovement();

private:
    FightCharacter character_;

    float moveSpeed_ = 0.05f;

    std::unique_ptr<EGGEngine::Model> model_ = nullptr;
    uint32_t textureHandle_ = 0;

    bool facingRight_ = true;

    EGGEngine::HitboxDebugRenderer hitboxRenderer_;
    bool showHitboxDebug_ = false;

    EGGEngine::WorldTransform identityTransform_;
};

