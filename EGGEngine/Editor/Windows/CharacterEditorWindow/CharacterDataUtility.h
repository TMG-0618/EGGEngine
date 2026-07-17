#pragma once
#include"Datas/HitBoxData.h"
inline HitboxKeyframe MakeKeyframe(
    int frame,
    const HitboxRect& rect)
{
    HitboxKeyframe key;
    key.timeline.frame = frame;
    key.box = rect;
    return key;
}

inline HitboxKeyframe MakeDefaultBodyKeyframe()
{
    return MakeKeyframe(0, { 0,0,100,200 });
}

inline HitboxKeyframe MakeDefaultAttackKeyframe()
{
    return MakeKeyframe(0, { 0,0,50,50 });
}

inline HitboxKeyframe MakeDefaultHurtKeyframe()
{
    return MakeKeyframe(0, { 0,0,100,200 });
}