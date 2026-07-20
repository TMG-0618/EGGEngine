#pragma once
#include"TimelineData.h"
#include <vector>
#include <string>

enum class BoxKind
{
    Body,       // ルート（位置アンカーのみ）
    BodyPart,   // ← 新規：頭・胴・脚などのパーツ
    Attack,
    Hurt,
    Projectile,
};

struct BoxRef
{
    BoxKind kind = BoxKind::Attack;
    int index = -1;

    bool operator==(const BoxRef& other) const
    {
        return kind == other.kind && index == other.index;
    }
};

struct HitboxRect
{
    float x = 0, y = 0, w = 50, h = 50;
};

struct HitboxKeyframe
{
    TimelineKey timeline;
    HitboxRect box;
};

struct HitboxTimelineTrack
{
    TimelineTrack track;
    std::vector<HitboxKeyframe>* source;
};

struct HitboxEntry
{
    std::vector<HitboxKeyframe> keyframes;
    int startFrame = 0;
    int endFrame = 3;
};

inline bool IsHitboxActiveAtFrame(const HitboxEntry& entry, int frame)
{
    return frame >= entry.startFrame && frame <= entry.endFrame;
}

//======================================================
// 名前付きボディパーツ（新規）
//======================================================
struct NamedHitboxEntry
{
    std::string name; // "Head", "Torso", "Legs" など
    HitboxEntry entry;
};

struct ProjectileData
{
    bool enabled = false;
    HitboxRect box;
    float speed = 10;
    int strength = 1;
    int hitCount = 1;
};