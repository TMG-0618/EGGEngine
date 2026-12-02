#pragma once
// ============================================================
// CharacterEditorWindow : 格ゲーのキャラメーカー (箱の人形のポーズ・2D の当たり判定・技のフレーム)
//
//   データと計算は EGGEngine/FightCharacter/FightRig.h。ファイルは resources/Characters/<名前>.fchar.json
//
//   ■プレビュー (真ん中)
//     ・箱の人形を 3D で描く (ImGui の描画リストに、エンジンの描画とは別に自分で描く。軽い)
//     ・カメラ : [横] (当たり判定を作る向き。2D) / [正面] / [自由] (右ドラッグで回す)。中ドラッグ / Alt + 左ドラッグで動かす、ホイールで寄る
//     ・丸 (手首・足首の目標) をドラッグ : IK で腕・脚が付いてくる。◇ (足元) / 胴をドラッグ : 体全体を動かす
//     ・部位をクリック : 選ぶ (左のパネルで角度などを変えられる)。Ctrl を押しながら動かすと 5 cm ごとに止まる
//     ・当たり判定 : 四角をクリックで選ぶ、中をドラッグで動かす、ふちをドラッグで大きさを変える
//     ・キーが無いフレームでポーズを変えると、そのフレームに自動でキーを打つ
//     ・基本の構え : 「今のポーズを基本の構えにする」でキャラの構えを決める。緑の ◆ は構えにつながったキーで、
//       構えを変えると一緒に変わる (新しい技の始め・終わりは最初からつながっている)。つながったキーを変えるとそのキーだけ外れる
//
//   ■タイムライン (下)
//     ・目盛りをクリック / ドラッグ : フレームを動かす。上の色の帯は 発生 (緑) / 持続 (赤) / 硬直 (青)
//     ・ポーズの行の ◆ : キー。クリックで選ぶ、ドラッグで動かす、右クリックで補間・コピー・削除
//     ・当たり判定の行の帯 : 出ているフレーム。真ん中をドラッグで動かす、端をドラッグで長さを変える
//
//   ■再生 (タイムラインの上) : |< 最初 / < 1 コマ戻る / 再生・一時停止 / > 1 コマ進む / >| 最後 /
//     フレーム番号を入れて移動 / 速さ (1/4・1/2・1・2 倍) / ループ (オフなら最後で止まる)
//
//   ■動き : タイムラインの「移動」の行に移動キー (速さ・保つ・重力)。「無敵」の行は 打撃 / 投げ / 空中攻撃 (対空)。
//     プレビューは技の動きを最初から計算して、軌道 (攻撃判定が出ている所は赤、着地待ちは青) と着地を見せる。
//     空中の技は「見るジャンプ」の「出すフレーム」から出したことにして見る (ジャンプ攻撃は動きを引き継ぐ)
//     「移動の技を作る」でしゃがみ・歩き・ジャンプ・着地・ダッシュ・バックステップのひな形を作る
//
//   ■モデル : 「モデル (見た目)」で FBX を選び、部位ごとのボーンを当てる (自動で当てはめられる)。
//     プレビューにモデルを重ねて、ポーズが写るのを見る (計算は FightRetarget)。「人形の寸法をモデルから取る」で体格を合わせる。
//     ゲームでは、そのモデルのオブジェクトに FightCharacter コンポーネントを付ける
//
//   ■コマンド : 技の設定の「部品」から 236 / 214 / 623 / 41236 / 63214 / [4]6 / [2]8 / 360 とボタンを選んで作る (書き方は FightCommand.h)
//     「コマンドの練習」: キーボードで技を出して試す。方向 = WASD / 矢印 / テンキー、ボタン = U I O (弱中強 P)、J K L (弱中強 K)、Esc で終わる
//
//   ■キー : K キーを打つ / Delete 選んだ当たり判定 (無ければ今のキー) を消す / Space 再生・一時停止 / ← → 1 コマ /
//           Home End 最初・最後 /
//           1 2 3 カメラ / Ctrl+Z / Ctrl+Y 元に戻す・やり直す / Ctrl+S 保存 / Ctrl+D 当たり判定を複製 /
//           Ctrl+C / Ctrl+V ポーズのコピー・貼り付け
// ============================================================
#ifdef EGG_EDITOR

#include <functional>
#include <string>
#include <vector>

#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/Editor/EditHistory.h"
#include "EGGEngine/FightCharacter/FightRig.h"
#include "EGGEngine/FightCharacter/FightMotion.h"
#include "EGGEngine/FightCharacter/FightRetarget.h"
#include "EGGEngine/Editor/Windows/CharacterEditorWindow/CharacterEditorModel.h"
#include "externals/imgui/imgui.h"

namespace EGGEngine {

    class CharacterEditorWindow : public EditorWindow {
    public:
        CharacterEditorWindow();

        const char* GetName() const override { return "格ゲーキャラメーカー"; }
        void Update() override {}
        void Draw() override;

    private:
        // ---- ファイル ----
        void RefreshFileList();
        bool OpenFile(const std::string& name);
        void NewCharacter(const std::string& name);
        void Save();
        void RequestAction(std::function<void()> action);   // 保存していない変更があれば確認してから
        void DrawUnsavedPopup();
        void MarkSaved();

        // ---- パネル ----
        void DrawToolbar();
        void DrawSidePanel();
        void DrawActionList();
        void DrawStanceSection();
        void DrawMotionSettings(Fight::Action& action);
        void DrawMoveControls(int index);
        void DrawInvulnControls(int index);
        void DrawTrail(ImDrawList* dl);
        void AddMoveKey();
        void AddInvuln();
        void SimulatePreview();              // 今の技の動きを最初から計算して trail_ に入れる
        int AirContextJump() const;
        void DrawCommandEditor(Fight::Action& action);   // コマンドの入力欄・部品・アイコン
        void DrawPracticeSection();          // コマンドの練習 (キーボードで技を出す)
        void TickPractice();
        void SetPracticing(bool on);                 // 練習中 : 60 フレーム / 秒で入力を読み、技を出す
        void DrawInputHistory(ImDrawList* dl, const ImVec2& topRight);
        int IdleAction() const;              // 練習で戻る技 (Idle の名前、無ければ最初のループする技)
        // コマンドのアイコン (矢印・溜め・1 回転・ボタン) を描く。描いた幅を返す
        static float DrawCommandIcons(ImDrawList* dl, const ImVec2& pos, const Fight::Command& command, float size);
        static void DrawDirIcon(ImDrawList* dl, const ImVec2& center, float size, int dir, ImU32 color);
        void DrawActionSettings();
        void DrawSelection();
        void DrawPartControls(int part);
        void DrawBoxControls(int index);
        void DrawAddBoxButtons();
        void DrawRigSettings();
        void DrawModelSection();             // 見た目のモデル (FBX) とボーンの対応表
        void LoadPreviewModel();
        void DrawModel(ImDrawList* dl);      // モデルを重ねて描く (CPU でスキニングして三角形を描く)
        void DrawViewport();
        void DrawTimeline();
        void DrawTransport();                // 再生のボタン (タイムラインの上)
        void TogglePlay();
        void StepFrame(int delta);
        void HandleShortcuts();

        // ---- 技とキー ----
        Fight::Action* CurrentAction();
        int Frames() const;
        Fight::PoseKey& EnsureKey();         // 今のフレームのキー (無ければ今のポーズで作る)
        Fight::PoseKey& EditableKey();       // ポーズを変えるときのキー (基本の構えにつながっていたら外す)
        void LinkStance();                   // 今のフレームを基本の構えにつなぐ
        void SetStanceFromCurrent();         // 今のポーズを基本の構えにする (つながったキーも全部変わる)
        void AddKey();
        void DeleteKeyAt(int frame);
        void PastePose();
        void SetPose(const Fight::PoseKey& pose);   // 今のフレームのキーをこのポーズにする (補間はそのまま)
        void Evaluate();                     // 今のフレームのポーズ・人形の形を求める
        void ClampSelection();

        // ---- カメラ ----
        enum class CameraMode { Side, Front, Free };
        struct View {
            ImVec2 min, size, center;
            Vector3 eye, right, up, forward;
            bool ortho = true;
            float scale = 200.0f;            // 正射影 : 1 m が何ピクセルか
            float focal = 500.0f;            // 透視 : 焦点距離 (ピクセル)
        };
        void SetCameraMode(CameraMode mode);
        void FrameView();                    // キャラと動きの軌道が全部入るように寄る (F)
        void UpdateView(const ImVec2& min, const ImVec2& size);
        bool Project(const Vector3& p, ImVec2& screen, float& depth) const;
        void Ray(const ImVec2& screen, Vector3& origin, Vector3& dir) const;
        bool HitPlane(const ImVec2& screen, const Vector3& point, const Vector3& normal, Vector3& hit) const;
        float PixelsToMeters(const Vector3& at, float pixels) const;

        // ---- プレビューの描画と操作 ----
        struct Face {
            ImVec2 pts[4];
            float depth = 0.0f;
            ImU32 fill = 0, line = 0;
            int part = -1;
            bool ball = false;
            ImVec2 ballCenter;
            float ballRadius = 0.0f;
        };
        void BuildFaces();
        void DrawGrid(ImDrawList* dl);
        void DrawBody(ImDrawList* dl);
        void DrawBoxes(ImDrawList* dl);
        void DrawHandles(ImDrawList* dl);
        int PickPart(const ImVec2& mouse) const;
        int PickHandle(const ImVec2& mouse) const;          // 0..3 = 手足の目標、4 = 足元
        int PickBox(const ImVec2& mouse, int& edges) const;  // edges : 1 左 2 右 4 下 8 上 (0 = 中)
        Vector3 HandlePosition(int handle) const;
        void MoveHandle(int handle, const Vector3& position);
        ImU32 PartColor(int part) const;
        static ImU32 BoxColor(Fight::BoxKind kind, float alpha);

        // ---- データ ----
        Fight::Character character_;
        std::string fileName_;              // 開いているファイルの名前 (拡張子なし。空 = まだ保存していない)
        std::string savedText_;
        bool dirty_ = false;
        std::vector<std::string> files_;
        char nameBuf_[64] = "NewCharacter";
        char newNameBuf_[64] = "NewCharacter";
        std::string status_;
        EditHistory<Fight::Character> history_;
        std::function<void()> pendingAction_;
        bool openUnsavedPopup_ = false;

        int action_ = 0;                     // 選んでいる技
        int frame_ = 0;                      // 今のフレーム
        bool playing_ = false;
        float playTime_ = 0.0f;
        float playSpeed_ = 1.0f;             // 再生の速さ (1 = 60 フレーム / 秒)
        bool loopPlayback_ = true;           // 最後まで行ったら最初から (オフなら最後で止まる)
        int selPart_ = -1;                   // 選んでいる部位
        int selBox_ = -1;                    // 選んでいる当たり判定
        int selMove_ = -1;                   // 選んでいる移動キー
        int selInvuln_ = -1;                 // 選んでいる無敵
        bool hasClipboard_ = false;
        Fight::PoseKey clipboard_;

        // 求めたポーズ
        Fight::Pose pose_;
        Fight::PoseResult result_;
        Fight::BodyMesh mesh_;
        std::vector<Face> faces_;

        // カメラ
        CameraMode cameraMode_ = CameraMode::Side;
        float yaw_ = 0.0f, pitch_ = 0.0f;
        float zoom_ = 2.4f;                  // 縦に何 m 見えるか
        Vector3 target_{ 0.0f, 0.9f, 0.0f };
        View view_;

        // 表示
        bool showBoxes_[static_cast<int>(Fight::BoxKind::kCount)] = { true, true, true, true };
        bool showBody_ = true;
        bool showGhost_ = true;              // 前後のキーの影
        bool mirrorRig_ = true;              // 人形の寸法を左右そろえて変える
        int dirtyCheck_ = 0;
        int menuKeyFrame_ = -1;              // 右クリックしたキーのフレーム

        // コマンドの練習
        bool practicing_ = false;
        bool savedNavKeyboard_ = false;
        float practiceTime_ = 0.0f;
        uint32_t practiceHeld_ = 0;
        Fight::InputHistory practiceHistory_;
        std::string practiceLast_;           // 最後に出た技

        // ドラッグ
        enum class Drag { None, Handle, Box, Orbit, Pan, Scrub, Key, Bar, MoveKey };
        Drag drag_ = Drag::None;
        int dragIndex_ = -1;                 // 手足の番号・当たり判定の番号・キーの番号
        int dragEdges_ = 0;                  // 当たり判定 : 動かすふち / 帯 : 1 始まり 2 終わり 3 全体
        Vector3 dragStart_;                  // 面の上の始めの点
        Vector3 dragOrigin_;                 // つかんだ物の始めの位置
        Fight::HitBox dragBox_;              // 動かす前の当たり判定
        int dragFrame_ = 0;                  // タイムライン : つかんだ所のフレーム
        int dragStartA_ = 0, dragStartB_ = 0;
        bool dragBarInvuln_ = false;         // 帯 : 無敵 (false = 当たり判定)

        // 動き (プレビュー)
        struct TrailPoint {
            Vector3 position;
            int frame = 0;                   // 技のフレーム (-1 = 着地した所)
            bool attack = false;             // 攻撃判定が出ている
            bool finished = false;           // 空中で技が終わって着地を待っている
        };
        bool showMotion_ = true;
        Vector3 motionOffset_;               // 今のフレームのキャラの位置
        std::vector<TrailPoint> trail_;      // 技の軌道 (フレームごと)
        std::vector<Vector3> contextTrail_;  // 空中の技 : 出すまでのジャンプの軌道
        int landFrame_ = 0;
        int airJump_ = -1;                   // 空中の技を見るときのジャンプ (-1 = 自動)
        int airStartFrame_ = 16;             // ジャンプの何フレーム目に出すか
        bool airContextGrounded_ = false;
        Fight::FighterState practiceState_;  // 練習中のキャラの位置・速さ

        // 見た目のモデル
        CharacterEditorModel::Loaded model_;
        std::string modelLoadedPath_;
        std::string modelStatus_;
        std::string modelInfo_;              // 読んだモデルの情報 (ボーンの数など)
        char modelPathBuf_[260] = "";
        Fight::Retargeter retargeter_;
        std::string retargetKey_;            // 作ったときの設定 (変わったら作り直す)
        std::vector<Matrix4x4> boneWorld_;
        std::vector<VertexData> skinned_;
        bool showModel_ = true;
        bool showBones_ = false;
    };

} // namespace EGGEngine

#endif
