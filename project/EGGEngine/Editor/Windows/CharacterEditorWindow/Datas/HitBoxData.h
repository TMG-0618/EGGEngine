#pragma once
#include"TimelineData.h"
#include <vector>
#include <string>

enum class Stance
{
    Stand,
    Crouch,
    Jump
};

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

// HitBoxData.h の末尾に追加
inline HitboxRect LerpRect(const HitboxRect& a, const HitboxRect& b, float t)
{
    HitboxRect r;
    r.x = a.x + (b.x - a.x) * t;
    r.y = a.y + (b.y - a.y) * t;
    r.w = a.w + (b.w - a.w) * t;
    r.h = a.h + (b.h - a.h) * t;
    return r;
}

// 現在フレームの実際の値を、前後のキーフレームから補間して返す（表示・当たり判定用）
inline HitboxRect EvaluateHitboxKeyframes(const std::vector<HitboxKeyframe>& keys, int frame)
{
    if (keys.empty()) return HitboxRect{};
    if (keys.size() == 1) return keys.front().box;

    if (frame <= keys.front().timeline.frame) return keys.front().box;
    if (frame >= keys.back().timeline.frame)  return keys.back().box;

    for (size_t i = 0; i + 1 < keys.size(); i++)
    {
        const auto& a = keys[i];
        const auto& b = keys[i + 1];

        if (frame >= a.timeline.frame && frame <= b.timeline.frame)
        {
            if (a.timeline.interpolation == TimelineInterpolation::Step)
                return a.box; // Step: 次のキーまで同じ値を維持

            float t = (b.timeline.frame == a.timeline.frame)
                ? 0.0f
                : (float)(frame - a.timeline.frame) / (float)(b.timeline.frame - a.timeline.frame);

            if (a.timeline.interpolation == TimelineInterpolation::Bezier)
                t = t * t * (3.0f - 2.0f * t); // 簡易イーズ。本格的なベジェ制御点は後日拡張

            return LerpRect(a.box, b.box, t);
        }
    }
    return keys.back().box;
}