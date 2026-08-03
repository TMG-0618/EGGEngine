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

// スタンスごとのボディパーツ調整（しゃがみ/ジャンプは縦に小さく横にわずかに広く）
inline std::vector<NamedHitboxEntry> MakeDefaultBodyPartsForStance(Stance stance)
{
    float shrinkY = 1.0f;
    float growX = 1.0f;

    switch (stance)
    {
    case Stance::Crouch:
        shrinkY = 0.75f;
        growX = 1.15f;
        break;
    case Stance::Jump:
        shrinkY = 0.85f;
        growX = 1.10f;
        break;
    default:
        break;
    }

    // 幅方向のスケール（中心軸x=0を維持したまま拡縮）
    auto scaleWidth = [&](float w)
        {
            return w * growX;
        };

    // ---- 1. 胴体（基準となるパーツ） ----
    float torsoBaseW = 120.0f;
    float torsoBaseH = 110.0f;

    float torsoW = scaleWidth(torsoBaseW);
    float torsoH = torsoBaseH * shrinkY;

    HitboxRect torso;
    torso.w = torsoW;
    torso.h = torsoH;
    torso.x = -torsoW * 0.5f;
    torso.y = -torsoH * 0.5f; // 胴の中心をy=0に置く（元の-55+110/2=0と対応）

    // ---- 2. 頭（胴の上端からのオフセット） ----
    float headBaseW = 120.0f;
    float headBaseH = 40.0f;
    float headGap = 0.0f; // 胴の上端に直接隣接させる場合は0。隙間を作りたければここを変える

    float headW = scaleWidth(headBaseW);
    float headH = headBaseH * shrinkY;

    HitboxRect head;
    head.w = headW;
    head.h = headH;
    head.x = -headW * 0.5f;
    head.y = torso.y - headGap - headH; // 胴の上端(torso.y)から、頭の高さ分だけ上に配置

    // ---- 3. 脚（胴の下端からのオフセット） ----
    float legsBaseW = 120.0f;
    float legsBaseH = 75.0f;
    float legsGap = 0.0f;

    float legsW = scaleWidth(legsBaseW);
    float legsH = legsBaseH * shrinkY;

    HitboxRect legs;
    legs.w = legsW;
    legs.h = legsH;
    legs.x = -legsW * 0.5f;
    legs.y = torso.y + torso.h + legsGap; // 胴の下端(torso.y + torso.h)から、脚を配置

    std::vector<NamedHitboxEntry> parts;
    parts.push_back(MakeBodyPart("Head", head));
    parts.push_back(MakeBodyPart("Torso", torso));
    parts.push_back(MakeBodyPart("Legs", legs));
    return parts;
}

// 頭・胴・脚に3分割したデフォルト構成（100x200の目安を踏襲）
inline std::vector<NamedHitboxEntry> MakeDefaultBodyParts()
{
    return MakeDefaultBodyPartsForStance(Stance::Stand); // Standはshrink/grow=1.0fなので同じ結果になる
}

// スタンス+ボタン名からラベルを生成（A, 2A, JAなど）
inline std::string MakeButtonLabel(Stance stance, char button)
{
    switch (stance)
    {
    case Stance::Crouch: return std::string("2") + button;
    case Stance::Jump:   return std::string("J") + button;
    default:             return std::string(1, button);
    }
}

// action.bodyPartsの中に該当パーツ名があればそれを使い、無ければcharacterのデフォルトから探す
inline const NamedHitboxEntry* FindBodyPartOverride(const ActionData& action, const std::string& name)
{
    for (auto& part : action.bodyParts)
        if (part.name == name) return &part;
    return nullptr;
}

// 「このアクション・このフレームで実際に使うべき身体パーツ矩形」を解決する
inline HitboxRect ResolveBodyPartRect(
    const CharacterData& character,
    const ActionData& action,
    const std::string& partName,
    int frame)
{
    if (const NamedHitboxEntry* overridePart = FindBodyPartOverride(action, partName))
    {
        if (IsHitboxActiveAtFrame(overridePart->entry, frame))
            return EvaluateHitboxKeyframes(overridePart->entry.keyframes, frame);
    }

    // 上書きが無い、または存在期間外 → デフォルトにフォールバック
    const auto& defaults = character.GetDefaultBody(action.stance);
    for (auto& def : defaults)
    {
        if (def.name == partName)
            return EvaluateHitboxKeyframes(def.entry.keyframes, frame);
    }

    return HitboxRect{};
}

// 表示・当たり判定に使う「今のアクションで存在するパーツ名一覧」
// デフォルトのパーツ名 + アクション固有の追加パーツ(蹴りで一時的に増える判定など)を合成する
inline std::vector<std::string> CollectBodyPartNames(const CharacterData& character, const ActionData& action)
{
    std::vector<std::string> names;
    for (auto& def : character.GetDefaultBody(action.stance))
        names.push_back(def.name);

    for (auto& part : action.bodyParts)
    {
        if (std::find(names.begin(), names.end(), part.name) == names.end())
            names.push_back(part.name); // デフォルトに無い、技固有の追加パーツ
    }

    return names;
}