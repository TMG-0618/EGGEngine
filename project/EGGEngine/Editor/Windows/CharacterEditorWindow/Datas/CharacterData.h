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

    std::vector<NamedHitboxEntry> standDefaultBody;
    std::vector<NamedHitboxEntry> crouchDefaultBody;
    std::vector<NamedHitboxEntry> jumpDefaultBody;

    // ---- 参考画像（キャラ単位で1枚） ----
    std::string referenceImagePath;       // 空なら未設定
    float referenceImageWidth = 200.0f;
    float referenceImageHeight = 200.0f;
    float referenceImageOffsetX = 0.0f;    // ルートからの表示オフセット
    float referenceImageOffsetY = 0.0f;

    const std::vector<NamedHitboxEntry>& GetDefaultBody(Stance stance) const
    {
        switch (stance)
        {
        case Stance::Crouch: return crouchDefaultBody;
        case Stance::Jump:   return jumpDefaultBody;
        default:             return standDefaultBody;
        }
    }
};