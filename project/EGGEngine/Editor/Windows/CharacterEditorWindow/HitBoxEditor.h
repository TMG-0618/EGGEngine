#pragma once
#ifdef EGG_EDITOR
#include <string>
#include <vector>
#include <memory>
#include<utility>
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include"EGGEngine/Editor/EditorWindow.h"
#include"Datas/CharacterData.h"
#include"TimelineEditor.h"

struct UndoState
{
    ActionData action;
};

class HitBoxEditor
{
public:

    void Draw(
        CharacterData& character,
        int& selectedActionIndex,
        int& currentPreviewFrame);

private:

    void DrawHitboxPreviewPanel(
        CharacterData& character,
        ActionData& action,
        ImVec2 canvasPos,
        ImVec2 canvasSize);

    void DrawKeyframeTimeline(ActionData& action,int& currentPreviewFrame);

    void DrawProjectileControls(ActionData& action);

    bool TryGetDisplayBox(ActionData& action, const BoxRef& ref, int frame, HitboxRect& outBox); // ← 新規
    bool IsSelected(const BoxRef&) const;
    void ToggleSelect(const BoxRef&, bool);
    void HandleCopyPaste(ActionData&);
    void DeleteSelectedBoxes(ActionData&);

    void PushUndo(const ActionData&);
    void Undo(ActionData&);
    void Redo(ActionData&);

    HitboxKeyframe* GetCurrentKeyframe(
        std::vector<HitboxKeyframe>& keyframes,
        int frame);

    HitboxKeyframe* GetOrCreateKeyframe(
        std::vector<HitboxKeyframe>& keyframes,
        int frame);

    void CreateTimelineTracks(
        ActionData& action,
        std::vector<HitboxTimelineTrack>& tracks);

    HitboxEntry* GetEntry(ActionData& action, const BoxRef& ref);

    void DrawBodyPartControls(ActionData& action);

    HitboxRect* GetOrCreateBoxPtr(ActionData& action, const BoxRef& ref);

    void ResetBodyPartsToDefault(ActionData& action);

    void DrawBoxNumericEditor(ActionData& action);

private:

    TimelineEditor timelineEditor_;

    std::vector<BoxRef> selectedBoxes_;
    std::vector<std::pair<BoxKind, HitboxRect>> clipboard_;

    std::vector<UndoState> undoStack_;
    std::vector<UndoState> redoStack_;
    static constexpr size_t kMaxUndoCount = 30;

    bool multiDragActive_ = false;
    bool wasUsingLastFrame_ = false;

    int currentPreviewFrame_ = 0;

    int lastActionIndex_ = -1;
    static constexpr float kGridSnapSize = 10.0f;
};
#endif