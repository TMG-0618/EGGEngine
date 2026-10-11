#pragma once
#include"EGGEngine//Editor/Windows/CharacterEditorWindow/Datas/HitBoxData.h"

enum class NumpadDirection
{
    N1 = 1, N2 = 2, N3 = 3, // 後ろ下、下、前下
    N4 = 4, N5 = 5, N6 = 6, // 後ろ、ニュートラル、前
    N7 = 7, N8 = 8, N9 = 9  // 後ろ上、上、前上
};

inline NumpadDirection GetNumpadDirection(bool up, bool down, bool left, bool right, bool facingRight)
{
    int vertical = 0;   // +1=上, -1=下, 0=無し
    if (up && !down) vertical = 1;
    else if (down && !up) vertical = -1;

    int horizontal = 0; // +1=前, -1=後ろ, 0=無し（facingRightを基準に前後を判定）
    if (facingRight)
    {
        if (right && !left) horizontal = 1;
        else if (left && !right) horizontal = -1;
    } else
    {
        if (left && !right) horizontal = 1;
        else if (right && !left) horizontal = -1;
    }

    if (vertical == 1)
    {
        if (horizontal == -1) return NumpadDirection::N7;
        if (horizontal == 1)  return NumpadDirection::N9;
        return NumpadDirection::N8;
    }
    if (vertical == -1)
    {
        if (horizontal == -1) return NumpadDirection::N1;
        if (horizontal == 1)  return NumpadDirection::N3;
        return NumpadDirection::N2;
    }
    if (horizontal == -1) return NumpadDirection::N4;
    if (horizontal == 1)  return NumpadDirection::N6;
    return NumpadDirection::N5; // ニュートラル
}

// テンキー方向→スタンス変換（1,2,3=しゃがみ／7,8,9=ジャンプ／それ以外=立ち）
inline Stance StanceFromNumpad(NumpadDirection dir)
{
    switch (dir)
    {
    case NumpadDirection::N1:
    case NumpadDirection::N2:
    case NumpadDirection::N3:
        return Stance::Crouch;
    case NumpadDirection::N7:
    case NumpadDirection::N8:
    case NumpadDirection::N9:
        return Stance::Jump;
    default:
        return Stance::Stand;
    }
}