#pragma once
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include<vector>
#include<string>
struct BoneKeyframe
{
    TimelineKey timeline;

    Vector3 position{};
    Vector3 rotation{};
    Vector3 scale{ 1,1,1 };
};

struct BoneAnimation
{
    std::string name;

    int parentIndex = -1;

    Vector3 defaultPosition{};
    Vector3 defaultRotation{};
    Vector3 defaultScale{ 1,1,1 };

    std::vector<BoneKeyframe> keyframes;
};