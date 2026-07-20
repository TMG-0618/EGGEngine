#pragma once
#include"Datas/HitBoxData.h"

inline HitboxKeyframe MakeKeyframe(int frame, const HitboxRect& rect)
{
    HitboxKeyframe key;
    key.timeline.frame = frame;
    key.box = rect;
    return key;
}

inline HitboxKeyframe MakeDefaultRootKeyframe()
{
    return MakeKeyframe(0, { 0, 0, 0, 0 }); // ルートはサイズを実質使わないので0でも良いが、後方互換のため残す
}

inline NamedHitboxEntry MakeBodyPart(const std::string& name, const HitboxRect& rect)
{
    NamedHitboxEntry part;
    part.name = name;
    part.entry.keyframes.push_back(MakeKeyframe(0, rect));
    part.entry.startFrame = 0;
    part.entry.endFrame = 999; // デフォルトは常時存在
    return part;
}

// 頭・胴・脚に3分割したデフォルト構成（100x200の目安を踏襲）
inline std::vector<NamedHitboxEntry> MakeDefaultBodyParts()
{
    std::vector<NamedHitboxEntry> parts;
    parts.push_back(MakeBodyPart("Head", { -60, -95,   120, 40 }));
    parts.push_back(MakeBodyPart("Torso", { -60,  -55,  120, 110 }));
    parts.push_back(MakeBodyPart("Legs", { -60, 55, 120,  75 }));
    return parts;
}

inline HitboxKeyframe MakeDefaultAttackKeyframe()
{
    return MakeKeyframe(0, { 0, 0, 50, 50 });
}

inline HitboxKeyframe MakeDefaultHurtKeyframe()
{
    return MakeKeyframe(0, { 0, 0, 100, 200 });
}

inline HitboxEntry MakeDefaultAttackEntry(int currentFrame)
{
    HitboxEntry entry;
    entry.keyframes.push_back(MakeDefaultAttackKeyframe());
    entry.startFrame = currentFrame;
    entry.endFrame = currentFrame + 3;
    return entry;
}

inline HitboxEntry MakeDefaultHurtEntry(int currentFrame)
{
    HitboxEntry entry;
    entry.keyframes.push_back(MakeDefaultHurtKeyframe());
    entry.startFrame = 0;
    entry.endFrame = 999;
    return entry;
}