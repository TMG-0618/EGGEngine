#include "TimelineEditor.h"
#include<cmath>
#include<algorithm>

namespace
{
    constexpr float kTrackHeight = 28.0f;
    constexpr float kKeyRadius = 6.0f;
}

void TimelineEditor::Draw(
    std::vector<HitboxTimelineTrack>& tracks,
    int& currentFrame)
{
    ImGui::BeginChild("Timeline", ImVec2(0, 180), true);

    ImGui::Text("Track Count : %d", (int)tracks.size());

    //--------------------------------------------------
    // 現在フレーム
    //--------------------------------------------------

    ImGui::SliderInt("Current Frame", &currentFrame, 0, 300);

    ImGui::Separator();

    //--------------------------------------------------
    // 各トラック描画
    //--------------------------------------------------

    for (auto& track : tracks)
    {
        DrawTrack(track,currentFrame);
        //DrawContextMenu(track);
    }

    DrawCurrentFrameLine();

    if (ImGui::IsKeyPressed(ImGuiKey_Delete))
    {
        for (auto& track : tracks)
        {

            if (!track.source)
                continue;

            auto& src = *track.source;

            src.erase(
                std::remove_if(
                    src.begin(),
                    src.end(),
                    [](const HitboxKeyframe& key)
                    {
                        return key.timeline.selected;
                    }),
                src.end());

            track.track.keys.clear();

            for (auto& key : src)
            {
                track.track.keys.push_back(&key.timeline);
            }
        }

        selectedKeys_.clear();
    }

    ImGui::EndChild();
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

    ImGui::InvisibleButton(
        "Track",
        ImVec2(frameWidth_ * 60.0f, kTrackHeight));
    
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
            newKey.timeline.interpolation =
                TimelineInterpolation::Step;

            //-------------------------------------------------
            // 一つ前のキーをコピー
            //-------------------------------------------------

            if (!track.source->empty())
            {
                HitboxKeyframe* prev = nullptr;

                for (auto& key : *track.source)
                {
                    if (key.timeline.frame <= currentFrame)
                    {
                        prev = &key;
                    }
                }

                if (prev)
                {
                    newKey.box = prev->box;
                }
            }

            track.source->push_back(newKey);

            //-------------------------------------------------
            // frame順に並べる
            //-------------------------------------------------

            std::sort(
                track.source->begin(),
                track.source->end(),
                [](const HitboxKeyframe& a,
                    const HitboxKeyframe& b)
                {
                    return a.timeline.frame <
                        b.timeline.frame;
                });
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

    float x =
        trackMin.x +
        key.frame * frameWidth_;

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

    //if (ImGui::IsItemDeactivatedAfterEdit())
    //{
    //    std::sort(
    //        track.source->begin(),
    //        track.source->end(),
    //        [](const HitboxKeyframe& a,
    //            const HitboxKeyframe& b)
    //        {
    //            return a.timeline.frame <
    //                b.timeline.frame;
    //        });

    //    // TimelineKey* を張り直す
    //    track.track.keys.clear();

    //    for (auto& key : *track.source)
    //    {
    //        track.track.keys.push_back(&key.timeline);
    //    }
    //}

    if (ImGui::BeginPopupContextItem())
    {
        DrawInterpolationMenu(key);

        ImGui::Separator();

        if (ImGui::MenuItem("削除"))
        {
            key.selected = true;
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

float TimelineEditor::FrameToX(int frame) const {
    return 120.0f +
        (frame - visibleStartFrame_) * frameWidth_;
}

int TimelineEditor::XToFrame(float x) const {

    return
        visibleStartFrame_ +
        static_cast<int>((x - 120.0f) / frameWidth_ + 0.5f);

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