// CharacterEditorWindow.h
#pragma once
#include "externals/imgui/imgui.h"
#include <string>
#include <vector>
#include <memory>
#include<utility>
#include "EGGEngine/Editor/EditorWindow.h" // 推定パス。実際のパスに合わせて
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"

namespace EGGEngine
{

    enum class BoxKind 
    {
        Body,
        Attack,
        Hurt,
        Projectile,
    };

    struct BoxRef
    {
        BoxKind kind = BoxKind::Attack;
        int index = -1; // Attack/Hurtのみ使用。Bodyは常に0扱い

        bool operator==(const BoxRef& other) const
        {
            return kind == other.kind && index == other.index;
        }
    };
    struct HitboxRect
    {
        float x = 0, y = 0, w = 50, h = 50; // キャラクター基準座標
    };

    struct BoneKeyframe
    {
        int frame = 0;

        Vector3 position{};
        Vector3 rotation{};
        Vector3 scale{ 1,1,1 };
    };

    struct BoneAnimation
    {
        std::string name;

        int parentIndex = -1;

        Vector3 defaultPosition{};
        Vector3 defaultRotation{};
        Vector3 defaultScale{ 1,1,1 };

        std::vector<BoneKeyframe> keyframes;
    };

    // ImGuizmoで動かすキーフレーム1つ分
    struct HitboxKeyframe
    {
        int frame = 0;           // このフレーム数から適用
        HitboxRect box;          // その時点での矩形
    };

    struct ProjectileData
    {
        bool enabled = false;

        HitboxRect box;

        float speed = 10;

        int strength = 1;

        int hitCount = 1;
    };

    struct ActionData
    {
        std::string name;

        enum class InputPattern
        {
            Neutral,       // 5ボタンの通常技用
            HadoukenFwd,   // 波動 (↓↘→)
            Tatsumaki,     // 竜巻 (↓↙←)
            Shoryuken,     // 昇竜 (→↓↘)
            ChargeBack,    // 溜め(←)→
            ChargeDown,    // 溜め(↓)↑
            Count
        };
        InputPattern pattern = InputPattern::Neutral;
        int buttonMask = 0; // ビットフラグ: P=1,K=2,S=4,HS=8,D=16

        int startupFrames = 0;
        int activeFrames = 0;
        int recoveryFrames = 0;
        int damage = 0;

        // ImGuizmoで編集するキーフレーム列（本体/攻撃/やられ判定を分けて持つ）
        std::vector<HitboxKeyframe> bodyKeyframes;
        std::vector<std::vector<HitboxKeyframe>> attackBoxKeyframes; // ボックスごとに配列
        std::vector<std::vector<HitboxKeyframe>> hurtBoxKeyframes;

        ProjectileData projectile;

        bool isDefaultButton = false; // GG準拠5ボタンの初期項目かどうか
    };

    struct CharacterData
    {
        std::string name;

        std::vector<BoneAnimation> skeleton;

        std::vector<ActionData> actions;
    };

    struct UndoState
    {
        std::vector<ActionData> actions;
    };


    class CharacterEditorWindow : public EditorWindow
    {
    public:
        void Draw() override;


    private:
        void DrawStartButton();
        void DrawActionList();
        void DrawCommandAddPopup();
        void DrawHitboxPreviewPanel(ImVec2 canvasPos, ImVec2 canvasSize);
        void DrawKeyframeTimeline(); // ImGuizmo + タイムラインUI
        void DrawStartMenu();

        void ReturnToStartMenu();

        HitboxRect* GetBoxPtr(ActionData& action, const BoxRef& ref);
        bool IsSelected(const BoxRef& ref) const;
        void ToggleSelect(const BoxRef& ref, bool additive);
        void HandleCopyPaste(ActionData& action);
		void DeleteSelectedBoxes(ActionData& action);
        void PushUndo();
        void Undo();
        void Redo();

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

        std::vector<UndoState> undoStack_;
        std::vector<UndoState> redoStack_;
        static constexpr size_t kMaxUndoCount = 30;
        bool wasUsingLastFrame_ = false;

        char characterName_[64] = "TestCharacter";
        std::vector<std::string> characterFiles_;

    };
}