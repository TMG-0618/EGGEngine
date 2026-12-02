#pragma once
#ifdef EGG_EDITOR

#include <cstdint>
#include <deque>
#include <filesystem>
#include <string>
#include <vector>

#include "EGGEngine/Editor/EditorWindow.h"
#include "externals/imgui/imgui.h"
#include "externals/ImGuizmo/ImGuizmo.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"

namespace EGGEngine {

class SceneObjectManager;
class GameViewWindow;

// ============================================================
// SceneEditor : 「今編集しているシーン」の SceneData を保持する窓口
//   各エディタウィンドウはここ経由で SceneData を読み書きする
// ============================================================
class SceneEditor {
public:
    static SceneEditor* GetInstance();

    void SetScene(SceneData* data, SceneObjectManager* manager, const std::string& savePath);
    void ClearScene();
    bool HasScene() const { return data_ != nullptr; }
    bool HasUnsavedChanges() const { return data_ != nullptr && data_->dirty; }
    // 開いているシーンのファイル (空ならファイルが無いシーン)
    const std::string& GetSavePath() const { return savePath_; }
    // 開いた・保存したときのファイルの更新時刻 (外 (git の Pull・ブランチの切り替え) で書き換わったかを見る用)
    std::filesystem::file_time_type GetKnownFileTime() const { return knownFileTime_; }
    void RememberFileTime() {
        std::error_code ec;
        knownFileTime_ = savePath_.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(savePath_, ec);
        if (ec) knownFileTime_ = std::filesystem::file_time_type{};
    }
    // 保存していない編集があるか (Play 中は、Play を始める前の状態で見る。Play 中の変化は Stop で戻るので数えない)
    bool HasUnsavedEdits() const { return data_ != nullptr && (playing_ ? snapshot_.dirty : data_->dirty); }

    SceneData* GetData() const { return data_; }
    SceneObjectManager* GetManager() const { return manager_; }

    uint32_t GetSelected() const { return selected_; }
    void Select(uint32_t id) { selected_ = id; }

    void Save();
    void DeleteSelected();
    void DuplicateSelected();

    // ---- 元に戻す / やり直す (Ctrl+Z / Ctrl+Y)・コピー / 貼り付け (Ctrl+C / Ctrl+V) ----
    //   シーンの中身 (オブジェクト・コンポーネントの値・ライトなど) の変化を、操作 1 回 (ドラッグなら離したとき) ずつ覚える。
    //   シーンを開き直す・切り替えると、覚えた物は消える。Play 中は使えない (コピーだけはできる)
    void UpdateEditHistory();           // 毎フレーム (Editor::DrawMenuBar) : 変化を覚える・ショートカット
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !playing_ && !undo_.empty(); }
    bool CanRedo() const { return !playing_ && !redo_.empty(); }
    void CopySelected();                // 選んでいるオブジェクト (と子) を覚える
    void Paste();                       // 覚えた物を、同じ位置・同じ親に出して選ぶ
    bool HasClipboard() const { return !clipboard_.empty(); }
    bool CanPaste() const { return !playing_ && data_ != nullptr && !clipboard_.empty(); }

    // ---- オブジェクトの追加(ヒエラルキーの「+」や、画像のドロップから呼ぶ) ----
    // 追加したオブジェクトは選択状態になる。名前が被ったら末尾に 001, 002 … が付く。
    // UI のまとまり(UICanvas 付きの「UI」)を追加する
    uint32_t AddCanvas();
    // UI の部品を追加する。kind : "Image" / "Text" / "Button" / "Gauge"
    //   parentId が 0 なら、選択中の UI(無ければシーン内の UI、それも無ければ新しく作った UI)の子にする
    uint32_t AddUIElement(const std::string& kind, uint32_t parentId = 0);
    // 状況に応じて出る画面(UIScreen)を追加する。pauseMenu = true ならポーズメニュー一式
    //   (Esc / START で開閉・後ろを暗くする・再開 / やり直す / タイトルへ のボタン)
    uint32_t AddScreen(bool pauseMenu);

    // ---- 画面(UIScreen)の編集用の表示 ----
    //   開始時に閉じている画面は、普段はエディタでも隠れている。「見る」にした画面だけ Game View に出る
    bool IsScreenPreviewed(uint32_t id) const;
    void SetScreenPreview(uint32_t id, bool show);
    void SoloScreen(uint32_t id);       // その画面だけを見る(他の画面は隠す)。id = 0 で全部隠す
    // 画像ファイルを UIImage として追加する。position は画面上の位置(基準解像度 1280 x 720 のピクセル)
    uint32_t AddUIImageFromFile(const std::string& texturePath, uint32_t parentId, const Vector3& position);
    // 基本の形などを追加する。kind : "Cube" / "Sphere" / "Empty"
    uint32_t AddPrimitive(const std::string& kind);
    // プリミティブのモデル (EngineResources/Primitives/ の obj) を、name という名前で原点に置いて選ぶ
    uint32_t AddPrimitiveModel(const std::string& name, const std::string& modelPath);
    // 新しい UI 部品の親にする UI(選択中の物が属する UI → シーン内の最初の UI → 無ければ新しく作る)
    uint32_t EnsureCanvas();

    // Play: 現在の SceneData を退避してコンポーネントを実行 / Stop: 退避したデータに戻す
    //   restartScene : SetRestartOnStop(true) のシーンなら、Stop の後にシーンを最初から作り直す
    //                  (シーン切り替えの途中など、作り直したくないときは false)
    void Play();
    void Stop(bool restartScene = true);
    bool IsPlaying() const { return playing_; }

    // 一時停止(Play 中にゲーム全体を止める。Play 前に押しておくと、止まった状態で始まる)。Stop で解除される
    void TogglePause();
    bool IsPaused() const { return paused_; }
    // 一時停止中に 1 フレームだけ進める
    void StepFrame();
    // Game View の上部に出す ▶ ⏸ ⏭ ■ ボタン(GameViewWindow から呼ばれる)
    void DrawPlayToolbar();

    // コードで動かすシーン用: Stop したらシーンを最初から作り直す(Player などがコードの初期状態に戻る)。
    // エディタで編集中の(未保存の)配置データは、作り直した後のシーンへ引き継ぐ。
    // シーンが切り替わると(ClearScene)オフに戻る。普通は EGGEngine/Core/PlayMode.h の EnablePlayStop() から使う
    void SetRestartOnStop(bool restart) { restartOnStop_ = restart; }
    bool IsRestartOnStop() const { return restartOnStop_; }

    // 親の付け替え。見た目(ワールド姿勢)が変わらないよう、ローカル値を計算し直す。循環になる指定は無視
    void SetParent(uint32_t id, uint32_t newParentId);

    // ギズモ / Inspector がポーズ(位置・回転・拡縮)を編集したことの通知(Animation ウィンドウの Auto Key 用)
    void NotifyPoseEdited() { if (previewId_ != 0) poseEdited_ = true; }
    bool ConsumePoseEdited() { const bool v = poseEdited_; poseEdited_ = false; return v; }

    // アニメーションのプレビュー: 編集中にオブジェクトの姿勢をカーブで一時的に上書きする。
    // Begin で元のポーズを退避し、End で書き戻す(Save / Play 時にも自動で End される)
    bool BeginAnimPreview(uint32_t id);
    void EndAnimPreview();
    bool IsAnimPreviewing() const { return previewId_ != 0; }
    uint32_t GetAnimPreviewId() const { return previewId_; }

    // アニメーション (Animation ウィンドウ) のプレビュー : rootId と子孫の姿勢を全部覚えておき、End で全部戻す
    //   (EndAnimPreview で終わる。保存・Play・元に戻すの前にも自動で終わる)
    struct PreviewPose {
        uint32_t id = 0;
        Vector3 translate{ 0.0f, 0.0f, 0.0f };
        Quaternion rotation;
        Vector3 eulerHint{ 0.0f, 0.0f, 0.0f };
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
        bool active = true;
    };
    bool BeginTreePreview(uint32_t rootId);
    bool IsTreePreview() const { return previewId_ != 0 && treePreview_; }
    // プレビューを終えたときに戻す姿勢 (キーの無い値を動かしたときは、ここも書き換えてシーンに残す)。無ければ nullptr
    PreviewPose* FindPreviewBase(uint32_t id) {
        for (auto& p : previewTree_) if (p.id == id) return &p;
        return nullptr;
    }

    // GameViewWindow::Draw() の ImGui::Image 直後に呼ぶ(D&D受け取り / ギズモ / ピック / コライダー表示)
    void DrawGameViewOverlay(GameViewWindow& view);

    // カメラ操作の抑制用。ギズモにマウスが乗っている/ドラッグ中なら true。
    // Scene::Update(DebugCamera) → Editor::End(ギズモ判定) の順なので、
    // 「直近1フレーム以内にギズモが反応していたか」で判定する
    bool IsGizmoActive() const {
        return ImGui::GetCurrentContext() && (ImGui::GetFrameCount() - gizmoActiveFrame_) <= 1;
    }

    // Explorer からのファイルドロップ取り込み
    void SetImportDirectory(const std::filesystem::path& dir) { importDir_ = dir; }
    void ImportFiles(const std::vector<std::filesystem::path>& files);
    uint32_t GetImportSerial() const { return importSerial_; }

private:
    uint32_t Pick(const Vector3& rayOrigin, const Vector3& rayDir) const;
    // Game View 上の UI 編集(白い枠・選択中の部品の枠・ドラッグでの移動 / 大きさ変更)。
    // マウスが UI の操作に使われている間は true(3D 側の選択やカメラ操作を止めるため)
    bool DrawUIOverlay(GameViewWindow& view);
    // ボタンのつながり(ピン・ワイヤ)を描いて、ワイヤを引く / 右クリックの操作をする。マウスを使ったら true
    bool DrawButtonWires(GameViewWindow& view, ImDrawList* dl, float kx, float ky, const ImVec2& imgMin,
        const ImVec2& mouse, const Vector2& mouseUI);

    // 選択中のオブジェクトの Joint のアンカー (黄色の丸) と IK のエフェクタ (水色の丸) を表示し、
    // ドラッグでモデルの面の上を動かす。丸にマウスが乗っている / ドラッグ中なら true (ギズモや選択のクリックを止めるため)
    bool DrawJointAnchorHandle(GameViewWindow& view);
    // CameraArea のピン (レールのピン / Fixed・LookAt のカメラの位置) を Game View で選んで動かす
    bool DrawCameraAreaHandles(GameViewWindow& view);
    // Fracture の分割面を Game View に描き、丸をクリックで選ぶ → ギズモで動かす・回す
    bool DrawFractureHandles(GameViewWindow& view);
    // Puddle の形の点を Game View に描き、丸をクリックで選ぶ → ギズモで水たまりの面の上を動かす
    bool DrawPuddleHandles(GameViewWindow& view);
public:
    // Puddle の選んでいる形の点 (Inspector と Game View で同じ物)。-1 = なし
    int GetPuddlePoint(uint32_t objectId) const { return puddlePointObject_ == objectId ? puddlePoint_ : -1; }
    void SetPuddlePoint(uint32_t objectId, int point) { puddlePointObject_ = objectId; puddlePoint_ = point; }
    // 水たまりを、ground の地形の子にして、真下の地形の面まで下ろす (Inspector の「地形に合わせる」)。動かしたら true
    bool FitPuddleToGround(uint32_t objectId);
private:
    int puddlePoint_ = -1;
    uint32_t puddlePointObject_ = 0;
public:
    // Fracture の選んでいる分割面 (Inspector と Game View で同じ物)。-1 = なし
    int GetFracturePlane(uint32_t objectId) const { return fracturePlaneObject_ == objectId ? fracturePlane_ : -1; }
    void SetFracturePlane(uint32_t objectId, int plane) { fracturePlaneObject_ = objectId; fracturePlane_ = plane; }
private:
    int fracturePlane_ = -1;
    uint32_t fracturePlaneObject_ = 0;
public:
    // CameraArea の選んでいるピン (Inspector と Game View で同じ物)。-1 = なし
    int GetCameraAreaPin(uint32_t objectId) const { return railPinObject_ == objectId ? railPin_ : -1; }
    void SetCameraAreaPin(uint32_t objectId, int pin) { railPinObject_ = objectId; railPin_ = pin; }
private:
    int railPin_ = -1;
    uint32_t railPinObject_ = 0;
    int surfaceDragging_ = 0;            // ドラッグ中の丸 (0 = なし, 1 = Joint, 2 = IK)

    // アニメーションのプレビューを始めたときの、Joint の角度 (End で戻す)
    bool previewHasJoint_ = false;
    Vector3 previewBaseJoint_{ 0.0f, 0.0f, 0.0f };
    void ImportObjDependencies(const std::filesystem::path& srcObj);
    // glTF (.gltf) が参照する .bin と画像を、元のフォルダから一緒にコピー
    void ImportGltfDependencies(const std::filesystem::path& srcGltf);

    SceneData* data_ = nullptr;
    SceneObjectManager* manager_ = nullptr;
    std::string savePath_;
    std::filesystem::file_time_type knownFileTime_{};

    // 元に戻す / やり直す
    struct HistoryState {
        SceneData data;
        std::string json;               // 比べる用 (保存する JSON と同じ)
    };
    void ResetHistory();
    void ApplyHistory(const HistoryState& state);
    HistoryState historyCurrent_;       // 今の状態 (最後に覚えた物)
    std::deque<HistoryState> undo_;
    std::vector<HistoryState> redo_;
    bool historyNeedsBaseline_ = true;  // シーンを開いた直後 : 次に落ち着いたときの状態を、最初の状態にする
    bool historyPending_ = false;       // 操作があった (落ち着いたら変わったかを見る)
    static constexpr size_t kMaxHistory = 100;
    // コピーした物 (シーンを切り替えても残る)
    std::vector<SceneObjectData> clipboard_;
    std::string clipboardScene_;        // コピーしたシーンのファイル
    uint32_t selected_ = 0;
    std::vector<uint32_t> screenPreview_;   // エディタで表示している画面(UIScreen)

    int  gizmoActiveFrame_ = -1000;   // ギズモが反応した最後の ImGui フレーム番号
    bool pickPending_ = false;
    // シーンのビュー右上の軸 (Blender と同じ。クリックでその向きから見る / ドラッグで回す)
    bool DrawNavigationGizmo(GameViewWindow& view, bool interactive);
    bool navPressed_ = false;
    bool navDragging_ = false;        // 左クリック押下中(離したときに選択判定する)

    bool playing_ = false;
    bool paused_ = false;             // 一時停止(⏸)
    SceneData snapshot_;              // Play 開始時点のデータ(Stop で書き戻す)

    // Stop でシーンを作り直すとき、編集中のデータを次のシーンへ引き継ぐ
    bool restartOnStop_ = false;
    bool hasRestoreData_ = false;
    std::string restorePath_;
    SceneData restoreData_;

    bool poseEdited_ = false;
    uint32_t previewId_ = 0;          // プレビュー中のオブジェクト(0 = していない)
    bool treePreview_ = false;        // BeginTreePreview (子孫も全部) のプレビュー
    std::vector<PreviewPose> previewTree_;
    Vector3 previewBasePos_{ 0.0f, 0.0f, 0.0f };
    Vector3 previewBaseRot_{ 0.0f, 0.0f, 0.0f };
    Vector3 previewBaseScale_{ 1.0f, 1.0f, 1.0f };

    ImGuizmo::OPERATION op_ = ImGuizmo::TRANSLATE;
    ImGuizmo::MODE mode_ = ImGuizmo::WORLD;

    std::filesystem::path importDir_{ "resources" };
    uint32_t importSerial_ = 0;
};

// ---------------- Windows ----------------

class HierarchyWindow : public EditorWindow {
public:
    const char* GetName() const override { return "Hierarchy"; }
    void Update() override {}
    void Draw() override;
};

class InspectorWindow : public EditorWindow {
public:
    const char* GetName() const override { return "Inspector"; }
    void Update() override {}
    void Draw() override;
};

// ============================================================
// Project ウィンドウ(旧 Asset Browser) : resources 以下のファイルを見る / 使う / 作る
//   ・フォルダはダブルクリックで中へ
//   ・.obj は Game View へドラッグで配置、画像は Game View か Hierarchy へドラッグで UI に
//   ・「+」→ Scene : 今見ているフォルダに、新しいシーン(*.scene.json)を作る
//   ・シーンのファイルはダブルクリックで開く
// ============================================================
class ProjectWindow : public EditorWindow {
public:
    const char* GetName() const override { return "Project"; }
    void Update() override {}
    void Draw() override;

private:
    struct Entry { std::filesystem::path path; bool isDir; };
    void Refresh();
    // 1 つの項目 (フォルダ / ファイル) を描く。フォルダに入ったなど、一覧を作り直すときは true
    bool DrawEntry(const Entry& e, bool grid);
    // 項目の右クリックメニュー
    void DrawEntryMenu(const Entry& e);

    // プロジェクトのフォルダ全体 (resources・Assets・ソースコードなど) を見せる。
    // ビルドの出力 (x64) と隠しフォルダ (.vs など) は出さない
    std::filesystem::path root_{ "." };
    std::filesystem::path current_{ "." };
    std::vector<Entry> entries_;
    std::string selected_;              // 選んでいる項目 (パス)
    float iconSize_ = 20.0f;            // アイコンの大きさ。大きくすると (40 以上) 並べて表示する
    bool needRefresh_ = true;
    uint32_t importSerial_ = 0;

    // 右クリック →「グラフを消す」の確認 (マテリアルグラフ / ポストエフェクトグラフのファイル)
    bool openDeleteGraphPopup_ = false;
    std::string deleteGraphPath_;
    std::string deleteGraphError_;

    // 「+」→ Scene の名前入力
    bool openNewScenePopup_ = false;
    char newSceneName_[64] = "NewScene";
    std::string newSceneMessage_;
};

// ============================================================
// Animation ウィンドウ : 選択中オブジェクトの TransformAnimation のキーフレームを編集する
//   Preview / Edit : ON の間、タイムライン上の時刻のポーズでオブジェクトを表示する
//   Auto Key       : ON の間、ギズモ / Inspector で動かした姿勢を、その時刻のキーとして記録する
// ============================================================
class AnimationWindow : public EditorWindow {
public:
    const char* GetName() const override { return "Transform Animation"; }
    void Update() override {}
    void Draw() override;

private:
    float time_ = 0.0f;
    float viewLength_ = 5.0f;         // タイムラインに表示する長さ(秒)
    bool autoKey_ = true;
    bool previewPlaying_ = false;
    bool draggingPlayhead_ = false;
    int selectedKey_ = -1;
    // プレビューで最後に書いた Joint の角度 (Inspector で変えられたかを見分ける)
    bool hasLastJoint_ = false;
    Vector3 lastJoint_{ 0.0f, 0.0f, 0.0f };
};

} // namespace EGGEngine

#endif