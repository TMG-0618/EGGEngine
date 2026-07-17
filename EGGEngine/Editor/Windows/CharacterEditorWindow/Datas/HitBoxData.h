#pragma once
#include"TimelineData.h"
enum class BoxKind
{
    Body,
    Attack,
    Hurt,
    Projectile,
};

struct BoxRef
{
    BoxKind kind = BoxKind::Attack;
    int index = -1; // Attack/Hurtのみ使用。Bodyは常に0扱い

    bool operator==(const BoxRef& other) const
    {
        return kind == other.kind && index == other.index;
    }
};
struct HitboxRect
{
    float x = 0, y = 0, w = 50, h = 50; // キャラクター基準座標
};

// ImGuizmoで動かすキーフレーム1つ分
struct HitboxKeyframe
{
    TimelineKey timeline;           // このフレーム数から適用
    HitboxRect box;          // その時点での矩形
};

struct HitboxTimelineTrack
{
    TimelineTrack track;

    std::vector<HitboxKeyframe>* source;
};

struct ProjectileData
{
    bool enabled = false;

    HitboxRect box;

    float speed = 10;

    int strength = 1;

    int hitCount = 1;
};