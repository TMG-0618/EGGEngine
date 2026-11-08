#include "FightCharacter.h"
#include <fstream>
#include <externals/nlohmann/json.hpp>
#include<numbers>

using json = nlohmann::json;

bool FightCharacter::LoadFromFile(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
        return false;

    json root;
    file >> root;

    data_.actions.clear();

    data_.referenceImagePath = root.value("ReferenceImagePath", "");
    data_.referenceImageWidth = root.value("ReferenceImageWidth", 100.0f);
    data_.referenceImageHeight = root.value("ReferenceImageHeight", 100.0f);
    data_.referenceImageOffsetX = root.value("ReferenceImageOffsetX", 0.0f);
    data_.referenceImageOffsetY = root.value("ReferenceImageOffsetY", 0.0f);

    if (!root.contains("Actions"))
        return false;

    for (const auto& jAction : root["Actions"])
    {
        ActionData action;

        action.name = jAction.value("Name", "");
        action.pattern = static_cast<ActionData::InputPattern>(jAction.value("Pattern", 0));
        action.buttonMask = jAction.value("ButtonMask", 0);
        action.startupFrames = jAction.value("Startup", 0);
        action.activeFrames = jAction.value("Active", 0);
        action.recoveryFrames = jAction.value("Recovery", 0);
        action.damage = jAction.value("Damage", 0);
        action.isDefaultButton = jAction.value("IsDefaultButton", false);
        action.stance = static_cast<Stance>(jAction.value("Stance", 0));

        if (jAction.contains("Body"))
        {
            for (const auto& jKey : jAction["Body"])
            {
                HitboxKeyframe key;
                key.timeline.frame = jKey["Frame"];
                auto rect = jKey["Rect"];
                key.box.x = rect["X"];
                key.box.y = rect["Y"];
                key.box.w = rect["W"];
                key.box.h = rect["H"];
                action.rootKeyframes.push_back(key);
            }
        }

        if (jAction.contains("BodyParts"))
        {
            for (const auto& jPart : jAction["BodyParts"])
            {
                NamedHitboxEntry part;
                part.name = jPart.value("Name", "");
                part.entry.startFrame = jPart.value("StartFrame", 0);
                part.entry.endFrame = jPart.value("EndFrame", 999);

                if (jPart.contains("Keyframes"))
                {
                    for (const auto& jKey : jPart["Keyframes"])
                    {
                        HitboxKeyframe key;
                        key.timeline.frame = jKey["Frame"];
                        auto rect = jKey["Rect"];
                        key.box.x = rect["X"];
                        key.box.y = rect["Y"];
                        key.box.w = rect["W"];
                        key.box.h = rect["H"];
                        part.entry.keyframes.push_back(key);
                    }
                }

                action.bodyParts.push_back(part);
            }
        }

        if (jAction.contains("AttackBoxes"))
        {
            for (const auto& jEntry : jAction["AttackBoxes"])
            {
                HitboxEntry entry;
                entry.startFrame = jEntry.value("StartFrame", 0);
                entry.endFrame = jEntry.value("EndFrame", 3);

                if (jEntry.contains("Keyframes"))
                {
                    for (const auto& jKey : jEntry["Keyframes"])
                    {
                        HitboxKeyframe key;
                        key.timeline.frame = jKey["Frame"];
                        auto rect = jKey["Rect"];
                        key.box.x = rect["X"];
                        key.box.y = rect["Y"];
                        key.box.w = rect["W"];
                        key.box.h = rect["H"];
                        entry.keyframes.push_back(key);
                    }
                }
                action.attackBoxKeyframes.push_back(entry);
            }
        }

        if (jAction.contains("HurtBoxes"))
        {
            for (const auto& jEntry : jAction["HurtBoxes"])
            {
                HitboxEntry entry;
                entry.startFrame = jEntry.value("StartFrame", 0);
                entry.endFrame = jEntry.value("EndFrame", 999);

                if (jEntry.contains("Keyframes"))
                {
                    for (const auto& jKey : jEntry["Keyframes"])
                    {
                        HitboxKeyframe key;
                        key.timeline.frame = jKey["Frame"];
                        auto rect = jKey["Rect"];
                        key.box.x = rect["X"];
                        key.box.y = rect["Y"];
                        key.box.w = rect["W"];
                        key.box.h = rect["H"];
                        entry.keyframes.push_back(key);
                    }
                }
                action.hurtBoxKeyframes.push_back(entry);
            }
        }

        data_.actions.push_back(action);
    }

    worldTransform_.Initialize();
    worldTransform_.SetRotateEuler(Vector3{ std::numbers::pi_v<float> / 2.0f, 0.0f, 0.0f });

    currentActionIndex_ = -1;
    currentFrame_ = 0;
    stance_ = Stance::Stand;

    loadedFilePath_ = path;
    if (std::filesystem::exists(path))
        lastWriteTime_ = std::filesystem::last_write_time(path);

    return true;
}

const ActionData* FightCharacter::GetCurrentAction() const
{
    if (currentActionIndex_ < 0 || currentActionIndex_ >= (int)data_.actions.size())
        return nullptr;
    return &data_.actions[currentActionIndex_];
}

bool FightCharacter::PlayAction(const std::string& actionName)
{
    bool isGoingToNeutral = (actionName == kNeutralActionName);
    if (!isGoingToNeutral && !IsInNeutral())
        return false;

    for (int i = 0; i < (int)data_.actions.size(); i++)
    {
        if (data_.actions[i].name == actionName)
        {
            currentActionIndex_ = i;
            currentFrame_ = 0; // Neutralでも技でも、開始時は必ず0に戻す
            return true;
        }
    }
    return false;
}

void FightCharacter::Update()
{
    const ActionData* action = GetCurrentAction();
    if (!action)
        return;

    if (action->name == kNeutralActionName)
    {
        // Neutralはフレームを進行させない（技ではないため）
        currentRootOffset_ = EvaluateKeyframe(action->rootKeyframes, 0);
        return;
    }

    currentFrame_++;

    currentRootOffset_ = EvaluateKeyframe(action->rootKeyframes, currentFrame_);

    if (IsActionFinished())
    {
        PlayAction(kNeutralActionName);
    }
}

int FightCharacter::GetTotalFrames() const
{
    const ActionData* action = GetCurrentAction();
    if (!action)
        return 0;
    return action->startupFrames + action->activeFrames + action->recoveryFrames;
}

bool FightCharacter::IsActionFinished() const
{
    return currentFrame_ >= GetTotalFrames();
}

WorldHitbox FightCharacter::ToWorldHitbox(const HitboxRect& rect) const
{
    WorldHitbox box;

    float baseX = worldTransform_.translate_.x;
    float baseY = worldTransform_.translate_.y;
    float baseZ = worldTransform_.translate_.z;

    float x0 = baseX + rect.x * kPixelToWorldScale;
    float y0 = baseY - rect.y * kPixelToWorldScale; // 画面下方向がy+のエディタ座標系をワールドのy+(上)に反転
    float x1 = x0 + rect.w * kPixelToWorldScale;
    float y1 = y0 - rect.h * kPixelToWorldScale;

    box.min = Vector3(x0, y1, baseZ - 0.01f);
    box.max = Vector3(x1, y0, baseZ + 0.01f);

    return box;
}

std::vector<WorldHitbox> FightCharacter::GetActiveAttackBoxesWorld() const
{
    std::vector<WorldHitbox> result;
    const ActionData* action = GetCurrentAction();
    if (!action) return result;

    for (auto& entry : action->attackBoxKeyframes)
    {
        if (currentFrame_ < entry.startFrame || currentFrame_ > entry.endFrame)
            continue;
        if (entry.keyframes.empty())
            continue;

        HitboxRect rect = EvaluateKeyframe(entry.keyframes, currentFrame_);
        result.push_back(ToWorldHitbox(rect));
    }

    return result;
}

std::vector<WorldHitbox> FightCharacter::GetActiveHurtBoxesWorld() const
{
    std::vector<WorldHitbox> result;
    const ActionData* action = GetCurrentAction();
    if (!action) return result;

    for (auto& entry : action->hurtBoxKeyframes)
    {
        if (currentFrame_ < entry.startFrame || currentFrame_ > entry.endFrame)
            continue;
        if (entry.keyframes.empty())
            continue;

        HitboxRect rect = EvaluateKeyframe(entry.keyframes, currentFrame_);
        result.push_back(ToWorldHitbox(rect));
    }

    return result;
}

std::vector<WorldHitbox> FightCharacter::GetActiveBodyPartsWorld() const
{
    std::vector<WorldHitbox> result;
    const ActionData* action = GetCurrentAction();
    if (!action) return result;

    for (auto& part : action->bodyParts)
    {
        if (!IsHitboxActiveAtFrame(part.entry, currentFrame_))
            continue;
        if (part.entry.keyframes.empty())
            continue;

        HitboxRect rect = EvaluateKeyframe(part.entry.keyframes, currentFrame_);
        result.push_back(ToWorldHitbox(rect));
    }

    return result;
}

HitboxRect FightCharacter::EvaluateKeyframe(const std::vector<HitboxKeyframe>& keys, int frame)
{
    if (keys.empty())
        return HitboxRect{};

    const HitboxKeyframe* result = &keys.front();
    for (auto& kf : keys)
    {
        if (kf.timeline.frame <= frame)
            result = &kf;
        else
            break;
    }
    return result->box;
}

WorldHitbox FightCharacter::GetRootWorldHitbox() const
{
    return ToWorldHitbox(currentRootOffset_);
}

std::string FightCharacter::GetCurrentActionName() const
{
    const ActionData* a = GetCurrentAction();
    return a ? a->name : std::string();
}

bool FightCharacter::IsInNeutral() const
{
    return GetCurrentActionName() == kNeutralActionName || currentActionIndex_ < 0;
}

// FightCharacter.cpp に追加
bool FightCharacter::IsActionable() const
{
    return IsInNeutral();
}

ActionPhase FightCharacter::GetCurrentPhase() const
{
    const ActionData* action = GetCurrentAction();
    if (!action || action->name == kNeutralActionName)
        return ActionPhase::None;

    if (currentFrame_ < action->startupFrames)
        return ActionPhase::Startup;
    if (currentFrame_ < action->startupFrames + action->activeFrames)
        return ActionPhase::Active;
    return ActionPhase::Recovery;
}

HitConfirmType FightCharacter::GetHitConfirmType() const
{
    switch (GetCurrentPhase())
    {
    case ActionPhase::Startup:
    case ActionPhase::Active:
        return HitConfirmType::Counter;
    case ActionPhase::Recovery:
        return HitConfirmType::Punish;
    default:
        return HitConfirmType::Normal;
    }
}

void FightCharacter::CheckForFileUpdate()
{
    if (loadedFilePath_.empty())
        return;
    if (!std::filesystem::exists(loadedFilePath_))
        return;

    auto currentWriteTime = std::filesystem::last_write_time(loadedFilePath_);
    if (currentWriteTime == lastWriteTime_)
        return; // 変更なし

    // ファイルが更新された → 再読み込み
    std::string path = loadedFilePath_; // LoadFromFileの中でloadedFilePath_が上書きされるため退避
    int savedFrame = currentFrame_;
    int savedActionIndex = currentActionIndex_;

    LoadFromFile(path);

    // 再生中の状態をできる範囲で復元（技名が変わっていなければ）
    if (savedActionIndex >= 0 && savedActionIndex < (int)data_.actions.size())
    {
        currentActionIndex_ = savedActionIndex;
        currentFrame_ = savedFrame;
    }
}