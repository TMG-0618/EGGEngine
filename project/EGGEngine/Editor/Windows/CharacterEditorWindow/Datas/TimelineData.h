#pragma once
#include<vector>
#include<string>

enum class TimelineInterpolation
{
    Step,
    Linear,
    Bezier,
};

enum class TimelineTrackType
{
    Hitbox,
    Bone,
    Projectile,
    Effect,
    Sound,
};

struct TimelineKey
{
    int frame = 0;

    bool selected;

    TimelineInterpolation interpolation =
        TimelineInterpolation::Step;
};

struct TimelineTrack
{
    TimelineTrackType type;

    std::string name;

    std::vector<TimelineKey*> keys;
};