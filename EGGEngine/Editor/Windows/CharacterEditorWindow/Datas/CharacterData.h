#pragma once
#include"ActionData.h"
#include"BoneData.h"
#include <string>
#include <vector>

struct CharacterData
{
    std::string name;

    std::vector<BoneAnimation> skeleton;

    std::vector<ActionData> actions;
};