#pragma once
#include<vector>
#include"string"
#include"HitBoxData.h"

struct ActionData
{
    std::string name;

    enum class InputPattern
    {
        Neutral,       // 5ボタンの通常技用
        HadoukenFwd,   // 波動 (↓↘→)
        Tatsumaki,     // 竜巻 (↓↙←)
        Shoryuken,     // 昇竜 (→↓↘)
        ChargeBack,    // 溜め(←)→
        ChargeDown,    // 溜め(↓)↑
        Count
    };
    InputPattern pattern = InputPattern::Neutral;
    int buttonMask = 0; // ビットフラグ: P=1,K=2,S=4,HS=8,D=16

    int startupFrames = 0;
    int activeFrames = 0;
    int recoveryFrames = 0;
    int damage = 0;

    // ImGuizmoで編集するキーフレーム列（本体/攻撃/やられ判定を分けて持つ）
    std::vector<HitboxKeyframe> bodyKeyframes;
    std::vector<std::vector<HitboxKeyframe>> attackBoxKeyframes; // ボックスごとに配列
    std::vector<std::vector<HitboxKeyframe>> hurtBoxKeyframes;

    ProjectileData projectile;

    bool isDefaultButton = false; // GG準拠5ボタンの初期項目かどうか
};