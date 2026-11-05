#pragma once
// ============================================================
// SceneTransitionEditorWindow : シーン遷移を作る・調整するウィンドウ (Scene Transition)
//   左: 遷移の一覧(作る / 複製 / 消す)
//   右: 設定と、ゲーム画面でのプレビュー(再生・ループ・止めた絵で確かめる)
//   設定を変えると自動で保存する(resources/transitions/<名前>.transition.json)
//   Ctrl+Z / Ctrl+Y : 設定を元に戻す / やり直す (選んでいる遷移ごと。別の遷移を選ぶと消える)
// ============================================================
#ifdef EGG_EDITOR
#include <string>
#include <vector>

#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/Editor/EditHistory.h"
#include "EGGEngine/SceneManager/SceneTransition.h"

namespace EGGEngine {

    class SceneTransitionEditorWindow : public EditorWindow {
    public:
        const char* GetName() const override { return "Scene Transition"; }
        void Draw() override;

    private:
        void Select(const std::string& name);
        void DrawList();
        void DrawPreview();
        bool DrawProperties();      // 変わったら true
        void DrawUsage();
        void Restart();             // 設定が変わったとき、プレビューを新しい設定で流し直す
        static std::string UniqueName(const std::string& base);
        static std::string CleanName(const std::string& name);

        bool initialized_ = false;
        std::string selected_;
        TransitionData data_;
        bool dirty_ = false;
        char renameBuffer_[64] = "";
        EditHistory<TransitionData> history_;
        void UndoRedo(bool redo);

        // プレビュー
        enum class PreviewMode { None, Playing, Frozen };
        PreviewMode previewMode_ = PreviewMode::None;
        bool loop_ = true;
        SceneTransition::Phase playOnly_ = SceneTransition::Phase::Idle;
        int scrubPhase_ = 0;        // 0 = Out, 1 = In
        float scrub_ = 0.5f;

        int testScene_ = 0;
    };

} // namespace EGGEngine
#endif
