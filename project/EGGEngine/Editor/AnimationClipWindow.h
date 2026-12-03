#pragma once
// ============================================================================
//  AnimationClipWindow : Unity の Animation / Animator ウィンドウにあたる物 (エディタだけ)
//
//  ■クリップ タブ (ドープシート)
//    ・Hierarchy で Animator が付いたオブジェクト (か、その子) を選ぶと、その下の関節が全部並ぶ
//      (Animator が無いときは選んだオブジェクトが一番上。🔒 で一番上を固定)
//    ・● 記録 : オンの間、Game View のギズモ / Inspector で関節を動かすと、今の時間にキーが打たれる
//               オフのときに動かした物は、時間を動かすと元に戻る (キーの無い値は、そのまま残る)
//    ・K : 選んでいるオブジェクトの回転 (と、動かした位置・大きさ) のキーを打つ
//    ・キーはクリックで選ぶ (Ctrl で足す)、ドラッグで動かす、何も無い所をドラッグで四角に囲んで選ぶ、右クリックで補間・削除
//      Delete 削除 / Ctrl+C・V コピー・今の時間に貼る / Ctrl+Z・Y 元に戻す / Space 再生 / ← → 1 コマ / Home・End / F 全体を見る
//      Ctrl + ホイールで拡大縮小、ホイールの真ん中のドラッグで横に動かす
//    ・ルーラーの下の行 : アニメーションイベント (右クリックで足す)。Animator が OnEvent(name, sender) に送る
//    ・クリップは変えるたびに自動で保存する (*.anim.json)
//
//  ■Animator タブ
//    ・ステート (名前・クリップ・速さ・最初のステート)、パラメータ、遷移 (条件・Exit Time・クロスフェード) を編集する
//    ・コントローラー (*.controller.json) も変えるたびに自動で保存する
//
//  ■プレビュー
//    ・クリップを開いている間、関節をクリップのポーズで表示する (SceneEditor::BeginTreePreview)。
//      シーンの保存・Play・ウィンドウを閉じると元のポーズに戻る (クリップのポーズはシーンに保存されない)
// ============================================================================
#ifdef EGG_EDITOR

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/Editor/EditHistory.h"
#include "EGGEngine/Animation/AnimClip.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "externals/imgui/imgui.h"

namespace EGGEngine {

    class AnimationClipWindow : public EditorWindow {
    public:
        AnimationClipWindow();
        ~AnimationClipWindow() override;

        static AnimationClipWindow* Instance();

        const char* GetName() const override { return "Animation"; }
        void Draw() override;
        void Finalize() override;

        // Project ウィンドウから開く
        void OpenClip(const std::string& path);
        void OpenController(const std::string& path);

    private:
        // ---- 対象 ----
        void UpdateRoot(SceneData& data);
        void SetRoot(SceneData& data, uint32_t id);
        void BuildHierarchy(SceneData& data);
        std::string PathOf(uint32_t id) const;
        uint32_t Resolve(const std::string& path) const;
        bool InSubtree(uint32_t id) const;
        ComponentData* AnimatorData(SceneData& data) const;

        // ---- クリップ ----
        void LoadClipFile(const std::string& path);
        void SaveClipIfChanged(bool busy);
        void DrawClipTab(SceneData& data);
        void DrawToolbar(SceneData& data);
        void DrawClipChooser(SceneData& data);
        void DrawNewClipPopup(SceneData& data);
        void UpdatePreview(SceneData& data);
        void EndMyPreview();
        void DrawDopesheet(SceneData& data);
        void DrawDetails();
        void HandleShortcuts(SceneData& data);
        void KeySelected(SceneData& data);
        void DeleteSelection();
        void CopySelection();
        void PasteAtTime();
        void SetInterpForSelection(Anim::Interp interp);
        void FinishKeyDrag();
        void ClipChanged() { clipChanged_ = true; forceApply_ = true; }

        // ---- コントローラー ----
        void LoadControllerFile(const std::string& path);
        void SaveControllerIfChanged(bool busy);
        void DrawAnimatorTab(SceneData& data);

        // ---- ファイルが外で書き換わったら読み直す (git の Pull・ほかのウィンドウ・AI など) ----
        void WatchFiles();
        static std::filesystem::file_time_type FileTime(const std::string& path);

        // ---- ファイル一覧 ----
        static std::vector<std::string> ScanFiles(const char* extension);
        static std::string UniquePath(const std::string& folder, const std::string& name, const char* extension);

        // 対象
        uint32_t rootId_ = 0;
        bool rootLocked_ = false;
        std::map<uint32_t, std::vector<uint32_t>> children_;    // 対象の下の親子 (毎フレーム作り直す)
        std::vector<uint32_t> subtree_;                         // 対象と子孫 (ヒエラルキーの順)
        std::map<uint32_t, std::string> paths_;
        std::map<std::string, uint32_t> pathToId_;

        // クリップ
        std::string clipPath_;
        Anim::Clip clip_;
        bool clipLoaded_ = false;
        bool clipChanged_ = false;
        EditHistory<Anim::Clip> clipHistory_;
        std::filesystem::file_time_type clipFileTime_{};
        std::vector<std::string> clipFiles_;

        // コントローラー
        std::string controllerPath_;
        Anim::Controller ctrl_;
        bool ctrlLoaded_ = false;
        bool ctrlChanged_ = false;
        EditHistory<Anim::Controller> ctrlHistory_;
        std::filesystem::file_time_type ctrlFileTime_{};
        float watchTimer_ = 0.0f;

        int tab_ = 0;                       // 0 = クリップ、1 = Animator
        int requestTab_ = -1;

        // 時間
        float time_ = 0.0f;
        bool playing_ = false;
        bool recording_ = false;
        float viewStart_ = 0.0f;
        float viewEnd_ = 2.0f;
        Anim::Interp defaultInterp_ = Anim::Interp::Smooth;

        // プレビュー : 最後に書いた姿勢 (Inspector / ギズモで変えられたかを見る)
        struct Applied {
            Vector3 pos{ 0.0f, 0.0f, 0.0f };
            Quaternion rot;
            Vector3 scale{ 1.0f, 1.0f, 1.0f };
            bool active = true;
        };
        std::map<uint32_t, Applied> applied_;
        std::set<uint32_t> held_;           // 記録オフで動かした物 (時間を動かすまでそのまま)
        bool forceApply_ = true;
        float lastAppliedTime_ = -1.0f;
        bool previewMine_ = false;

        // 選択とドラッグ
        std::set<uint32_t> selKeys_;
        std::set<uint32_t> selEvents_;
        enum class Drag { None, Keys, Playhead, Box, Pan };
        Drag drag_ = Drag::None;
        ImVec2 dragStartMouse_{ 0.0f, 0.0f };
        float dragStartView_ = 0.0f;
        std::map<uint32_t, float> dragOrigKeys_;
        std::map<uint32_t, float> dragOrigEvents_;

        // 行 (毎フレーム作り直す)
        struct Row {
            enum Kind { All, Object, Track, Missing } kind = All;
            uint32_t objectId = 0;
            std::string path;
            Anim::Prop prop = Anim::Prop::Rotation;
            int depth = 0;
            float y0 = 0.0f, y1 = 0.0f;     // 画面の上下 (描いたときに入れる)
        };
        std::vector<Row> rows_;
        std::set<std::string> collapsed_;   // たたんでいるオブジェクトの path

        // 右クリック
        int ctxRow_ = -1;
        float ctxTime_ = 0.0f;

        // コピー
        struct CopiedKey {
            std::string path;
            Anim::Prop prop = Anim::Prop::Rotation;
            float dt = 0.0f;
            Anim::Value value;
            Anim::Interp interp = Anim::Interp::Linear;
            Vector3 euler{ 0.0f, 0.0f, 0.0f };
        };
        std::vector<CopiedKey> clipboard_;

        // 新しいクリップ
        char newClipName_[64] = "NewClip";
        bool newClipAddState_ = true;
        std::string newClipError_;
    };

} // namespace EGGEngine

#endif
