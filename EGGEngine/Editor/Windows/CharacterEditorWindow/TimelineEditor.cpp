#include "TimelineEditor.h"
#ifdef _DEBUG
#include<cmath>
#include<algorithm>
#include"externals/imgui/imgui.h"

namespace
{
    constexpr float kTrackHeight = 28.0f;
    constexpr float kKeyRadius = 6.0f;
}

void TimelineEditor::Draw(
    std::vector<HitboxTimelineTrack>& tracks,
    int& currentFrame,
    int startupFrames,
    int activeFrames,
    int recoveryFrames)
{
    ImGui::BeginChild("Timeline", ImVec2(0, 200), true); // 帯の分、高さを少し増やしても良い
    timelineOrigin_ = ImGui::GetCursorScreenPos();

    int totalFrames = startupFrames + activeFrames + recoveryFrames;

    UpdateFrameWidth(totalFrames);

    ImGui::Text("Track Count : %d", (int)tracks.size());

    ImGui::SliderInt("Current Frame", &currentFrame, 0, totalFrames); // ← 300固定から変更

    ImGui::Separator();

    // ---- フェーズ帯（発生前/攻撃持続/後隙）を描画 ----
    DrawPhaseBands(startupFrames, activeFrames, recoveryFrames);

    ImGui::Separator();

    for (auto& track : tracks)
    {
        DrawTrack(track, currentFrame);
    }

    DrawCurrentFrameLine();

    if (deleteRequested_)
    {
        for (auto& track : tracks)
        {
            if (!track.source) continue;
            auto& src = *track.source;

            src.erase(
                std::remove_if(src.begin(), src.end(),
                    [](const HitboxKeyframe& key) { return key.timeline.selected; }),
                src.end());

            RebuildKeyPointers(track);
        }
        selectedKeys_.clear();
        deleteRequested_ = false;
    }

    ImGui::EndChild();
}

void TimelineEditor::DrawPhaseBands(int startupFrames, int activeFrames, int recoveryFrames)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    const float bandHeight = 20.0f;

    int startupEnd = startupFrames;                    // [0, startupEnd) 発生前
    int activeEnd = startupFrames + activeFrames;      // [startupEnd, activeEnd) 攻撃持続
    int recoveryEnd = activeEnd + recoveryFrames;         // [activeEnd, recoveryEnd) 後隙

    auto drawBand = [&](int from, int to, ImU32 col)
        {
            float x0 = FrameToX(from);
            float x1 = FrameToX(to);
            dl->AddRectFilled(ImVec2(x0, pos.y), ImVec2(x1, pos.y + bandHeight), col);
        };

    drawBand(0, startupEnd, IM_COL32(90, 90, 90, 150));            // 発生前：グレー
    drawBand(startupEnd, activeEnd, IM_COL32(200, 60, 60, 150));   // 攻撃持続：赤
    drawBand(activeEnd, recoveryEnd, IM_COL32(60, 90, 200, 150));  // 後隙：青

    // 区切り線
    dl->AddLine(ImVec2(FrameToX(startupEnd), pos.y), ImVec2(FrameToX(startupEnd), pos.y + bandHeight), IM_COL32(255, 255, 255, 200), 1.5f);
    dl->AddLine(ImVec2(FrameToX(activeEnd), pos.y), ImVec2(FrameToX(activeEnd), pos.y + bandHeight), IM_COL32(255, 255, 255, 200), 1.5f);

    ImGui::Dummy(ImVec2(0, bandHeight));

    ImGui::TextDisabled("発生前(灰) / 攻撃持続(赤) / 後隙(青)");
}

void TimelineEditor::DrawTrack(HitboxTimelineTrack& track,int& currentFrame)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    //---------------------------------------
    // ラベル
    //---------------------------------------

    ImGui::Text("%s", track.track.name.c_str());
    ImGui::SameLine();

    //---------------------------------------
    // トラック全体をクリック領域にする
    //---------------------------------------

    ImGui::PushID(track.track.name.c_str());

    ImGui::SetNextItemAllowOverlap();

    ImGui::InvisibleButton(
        "Track",
        ImVec2(frameWidth_ * (float)totalFrames_, kTrackHeight));
    
    ImVec2 min = ImGui::GetItemRectMin();
    ImVec2 max = ImGui::GetItemRectMax();

    if (ImGui::IsItemHovered() &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Right))
    {
        ImGui::OpenPopup("TrackPopup");
    }

    //---------------------------------------
    // タイムラインの線
    //---------------------------------------

    float centerY = (min.y + max.y) * 0.5f;

    drawList->AddLine(
        ImVec2(min.x, centerY),
        ImVec2(max.x, centerY),
        IM_COL32(120, 120, 120, 255),
        1.0f);

    //---------------------------------------
    // キー描画
    //---------------------------------------

    for (TimelineKey* key : track.track.keys)
    {
        if (!key)
            continue;

        float x = min.x + key->frame * frameWidth_;

        DrawKey(
            track,
            *key,
            min,
            centerY);
    }

    //---------------------------------------
    // 右クリックメニュー
    //---------------------------------------

    if (ImGui::BeginPopup("TrackPopup"))
    {
        if (ImGui::MenuItem("キー追加"))
        {
            HitboxKeyframe newKey;
            newKey.timeline.frame = currentFrame;
            newKey.timeline.selected = false;
            newKey.timeline.interpolation = TimelineInterpolation::Step;

            if (!track.source->empty())
            {
                HitboxKeyframe* prev = nullptr;
                for (auto& key : *track.source)
                {
                    if (key.timeline.frame <= currentFrame)
                        prev = &key;
                }
                if (prev)
                    newKey.box = prev->box;
            }

            track.source->push_back(newKey);

            std::sort(
                track.source->begin(),
                track.source->end(),
                [](const HitboxKeyframe& a, const HitboxKeyframe& b)
                { return a.timeline.frame < b.timeline.frame; });

            RebuildKeyPointers(track); // ← これが無かったのが2つ目のバグの根本原因
        }

        ImGui::EndPopup();
    }

    ImGui::PopID();
}

void TimelineEditor::DrawKey(
    HitboxTimelineTrack& track,
    TimelineKey& key,
    const ImVec2& trackMin,
    float centerY)
{
    ImDrawList* drawList =
        ImGui::GetWindowDrawList();

    float x = FrameToX(key.frame);

    ImVec2 center(x, centerY);

    drawList->AddCircleFilled(
        center,
        kKeyRadius,
        key.selected ?
        IM_COL32(255, 120, 0, 255) :
        IM_COL32(255, 220, 0, 255));

    ImGui::SetCursorScreenPos(
        {
            center.x - kKeyRadius,
            center.y - kKeyRadius
        });

    ImGui::PushID(&key);

    ImGui::InvisibleButton(
        "Key",
        ImVec2(
            kKeyRadius * 2,
            kKeyRadius * 2));

    if (ImGui::IsItemClicked())
    {
        for (TimelineKey* k : selectedKeys_)
        {
            k->selected = false;
        }

        selectedKeys_.clear();

        key.selected = true;
        selectedKeys_.push_back(&key);
    }

    if (ImGui::IsItemActive())
    {
        float mouseX =
            ImGui::GetMousePos().x;

        key.frame =
            std::max(
                0,
                (int)((mouseX - trackMin.x) / frameWidth_ + 0.5f));
    }

    if (ImGui::IsItemDeactivated())
    {
        std::sort(
            track.source->begin(),
            track.source->end(),
            [](const HitboxKeyframe& a, const HitboxKeyframe& b)
            { return a.timeline.frame < b.timeline.frame; });

        RebuildKeyPointers(track);

        key.selected = false;

        auto it = std::find(selectedKeys_.begin(), selectedKeys_.end(), &key);
        if (it != selectedKeys_.end())
            selectedKeys_.erase(it);
    }

    if (ImGui::BeginPopupContextItem())
    {
        DrawInterpolationMenu(key);

        ImGui::Separator();

        if (ImGui::MenuItem("削除"))
        {
            // 単一選択に切り替えてから削除リクエストを立てる
            for (TimelineKey* k : selectedKeys_)
                k->selected = false;
            selectedKeys_.clear();

            key.selected = true;
            selectedKeys_.push_back(&key);

            deleteRequested_ = true; // 実削除はDraw()側でまとめて行う
        }

        ImGui::EndPopup();
    }

    ImGui::PopID();
}

void TimelineEditor::DrawCurrentFrameLine()
{

}

void TimelineEditor::DrawContextMenu(
    TimelineTrack& track)
{
}

TimelineKey* TimelineEditor::HitTestKey(
    TimelineTrack& track)
{
    ImVec2 mouse = ImGui::GetMousePos();

    float y = ImGui::GetCursorScreenPos().y;

    for (TimelineKey* key : track.keys)
    {
        if (!key)
            continue;

        float x = FrameToX(key->frame);

        ImVec2 min(
            x - kKeyRadius,
            y - kKeyRadius);

        ImVec2 max(
            x + kKeyRadius,
            y + kKeyRadius);

        if (mouse.x >= min.x &&
            mouse.x <= max.x &&
            mouse.y >= min.y &&
            mouse.y <= max.y)
        {
            return key;
        }
    }

    return nullptr;
}

float TimelineEditor::FrameToX(int frame) const
{
    return timelineOrigin_.x + kLeftMargin + (frame - visibleStartFrame_) * frameWidth_;
}

int TimelineEditor::XToFrame(float x) const
{
    return visibleStartFrame_ + static_cast<int>((x - timelineOrigin_.x - kLeftMargin) / frameWidth_ + 0.5f);
}

void TimelineEditor::DrawInterpolationMenu(
    TimelineKey& key)
{
    if (ImGui::MenuItem(
        "Step",
        nullptr,
        key.interpolation ==
        TimelineInterpolation::Step))
    {
        key.interpolation =
            TimelineInterpolation::Step;
    }

    if (ImGui::MenuItem(
        "Linear",
        nullptr,
        key.interpolation ==
        TimelineInterpolation::Linear))
    {
        key.interpolation =
            TimelineInterpolation::Linear;
    }

    if (ImGui::MenuItem(
        "Bezier",
        nullptr,
        key.interpolation ==
        TimelineInterpolation::Bezier))
    {
        key.interpolation =
            TimelineInterpolation::Bezier;
    }
}

// TimelineEditor.cpp に追加
void TimelineEditor::RebuildKeyPointers(HitboxTimelineTrack& track)
{
    if (!track.source)
        return;

    track.track.keys.clear();
    for (auto& key : *track.source)
        track.track.keys.push_back(&key.timeline);
}

void TimelineEditor::UpdateFrameWidth(int totalFrames)
{
    totalFrames_ = std::max(totalFrames, 1);

    float availWidth = ImGui::GetContentRegionAvail().x;
    float usableWidth = availWidth - kLeftMargin;

    constexpr float kMinFrameWidth = 2.0f; // 下限だけ残す

    if (usableWidth > 0.0f)
    {
        frameWidth_ = std::max(usableWidth / (float)totalFrames_, kMinFrameWidth);
    } else
    {
        frameWidth_ = kMinFrameWidth;
    }
}
#endif