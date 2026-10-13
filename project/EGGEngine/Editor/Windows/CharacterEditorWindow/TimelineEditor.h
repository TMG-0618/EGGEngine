#pragma once
#ifdef EGG_EDITOR
#include"externals/imgui/imgui.h"
#include "Datas/TimelineData.h"
#include"Datas/HitBoxData.h"



class TimelineEditor
{
public:

        void Draw(
            std::vector<HitboxTimelineTrack>& tracks,
            int& currentFrame,
            int startupFrames,  
            int activeFrames,
            int recoveryFrames);

private:

    void DrawTrack(
        HitboxTimelineTrack& track,
        int& currentFrame);

    void DrawCurrentFrameLine();

    void DrawKey(
        HitboxTimelineTrack& track,
        TimelineKey& key,
        const ImVec2& trackMin,
        float centerY);

    void DrawContextMenu(
        TimelineTrack& track);

    TimelineKey* HitTestKey(
        TimelineTrack& track);

    void DrawPhaseBands(int startupFrames, int activeFrames, int recoveryFrames);

    void UpdateFrameWidth(int totalFrames);

    float FrameToX(int frame) const;
    int XToFrame(float x) const;

    void DrawInterpolationMenu(
        TimelineKey& key);

    void RebuildKeyPointers(HitboxTimelineTrack& track);

private:

    std::vector<TimelineKey*> selectedKeys_;

    bool draggingKey_ = false;

    float frameWidth_ = 12.0f;
    static constexpr float kLeftMargin = 100.0f;
    int visibleStartFrame_ = 0;

    bool deleteRequested_ = false;
    int totalFrames_ = 60;

    ImVec2 timelineOrigin_{ 0.0f, 0.0f };
};

#endif