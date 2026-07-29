#pragma once
#include<vector>
#include"string"
#include"HitBoxData.h"

struct ActionData
{
    std::string name;

    enum class InputPattern
    {
        Neutral, HadoukenFwd, Tatsumaki, Shoryuken, ChargeBack, ChargeDown, Count
    };

    Stance stance = Stance::Stand;

    InputPattern pattern = InputPattern::Neutral;
    int buttonMask = 0;

    int startupFrames = 3;
    int activeFrames = 3;
    int recoveryFrames = 9;
    int damage = 0;

    std::vector<HitboxKeyframe> rootKeyframes;   // ← bodyKeyframesから改名。位置アンカーのみ
    std::vector<NamedHitboxEntry> bodyParts;     // ← 新規：頭・胴・脚などの矩形群

    std::vector<HitboxEntry> attackBoxKeyframes; // 変更なし
    std::vector<HitboxEntry> hurtBoxKeyframes;   // 変更なし

    ProjectileData projectile;

    bool isDefaultButton = false;
};