#pragma once
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"

// ワールド座標に変換済みの矩形(AABB)
struct WorldHitbox
{
    Vector3 min; // 左上手前
    Vector3 max; // 右下奥
};