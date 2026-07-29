// CharacterEditorWindow.h
#pragma once
#include "externals/imgui/imgui.h"
#include <string>
#include <vector>
#include <memory>
#include<utility>
#include "EGGEngine/Editor/EditorWindow.h" // 推定パス。実際のパスに合わせて
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include"Datas/CharacterData.h"
#include "HitBoxEditor.h"

namespace EGGEngine
{
    struct CharacterUndoState
    {
        CharacterData character;
    };

    class CharacterEditorWindow : public EditorWindow
    {
    public:
        void Draw() override;

        // CharacterEditorWindow.h に追加
        const char* GetName() const override { return "格ゲーキャラメーカー"; }

    private:
        void DrawStartButton();
        void DrawActionList();
        void DrawCommandAddPopup();
        void DrawStartMenu();

        void ReturnToStartMenu();

        void RefreshSelection();
        void PushCharacterUndo();
        void UndoCharacter();
        void RedoCharacter();

        void SaveCharacter(const std::string& path);
        void LoadCharacter(const std::string& path);
        void RefreshCharacterList();

        CharacterData character_;

        bool creationStarted_ = false;
        int selectedActionIndex_ = -1;
        int currentPreviewFrame_ = 0; // タイムライン上の再生位置

        // ImGuizmo操作用のワーク行列（選択中ボックスの現在値をここに変換して渡す）
        float gizmoMatrix_[16] = {};

        int selectedBoxIndex_ = -1;

        std::vector<BoxRef> selectedBoxes_;                 // 複数選択リスト
        std::vector<std::pair<BoxKind, HitboxRect>> clipboard_; // コピペ用
        bool multiDragActive_ = false;                      // 複数選択の同時ドラッグ中フラグ

        std::vector<CharacterUndoState> undoStack_;
        std::vector<CharacterUndoState> redoStack_;
        static constexpr size_t kMaxUndoCount = 30;
        bool wasUsingLastFrame_ = false;

        char characterName_[64] = "TestCharacter";
        std::vector<std::string> characterFiles_;

        Stance selectedStance_ = Stance::Stand;

         HitBoxEditor hitBoxEditor_;

    };
}