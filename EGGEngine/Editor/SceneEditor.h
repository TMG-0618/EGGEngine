#pragma once
#ifdef _DEBUG

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "EGGEngine/Editor/EditorWindow.h"
#include "externals/imgui/imgui.h"
#include "externals/ImGuizmo/ImGuizmo.h"
#include "EGGEngine/SceneData/SceneData.h"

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

    SceneData* GetData() const { return data_; }
    SceneObjectManager* GetManager() const { return manager_; }

    uint32_t GetSelected() const { return selected_; }
    void Select(uint32_t id) { selected_ = id; }

    void Save();
    void DeleteSelected();
    void DuplicateSelected();

    // Play: 現在の SceneData を退避してコンポーネントを実行 / Stop: 退避したデータに戻す
    void Play();
    void Stop();
    bool IsPlaying() const { return playing_; }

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
    void ImportObjDependencies(const std::filesystem::path& srcObj);

    SceneData* data_ = nullptr;
    SceneObjectManager* manager_ = nullptr;
    std::string savePath_;
    uint32_t selected_ = 0;

    int  gizmoActiveFrame_ = -1000;   // ギズモが反応した最後の ImGui フレーム番号
    bool pickPending_ = false;        // 左クリック押下中(離したときに選択判定する)

    bool playing_ = false;
    SceneData snapshot_;              // Play 開始時点のデータ(Stop で書き戻す)

    bool poseEdited_ = false;
    uint32_t previewId_ = 0;          // プレビュー中のオブジェクト(0 = していない)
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

class AssetBrowserWindow : public EditorWindow {
public:
    const char* GetName() const override { return "Asset Browser"; }
    void Update() override {}
    void Draw() override;

private:
    struct Entry { std::filesystem::path path; bool isDir; };
    void Refresh();

    std::filesystem::path root_{ "resources" };
    std::filesystem::path current_{ "resources" };
    std::vector<Entry> entries_;
    bool needRefresh_ = true;
    uint32_t importSerial_ = 0;
};

// ============================================================
// Animation ウィンドウ : 選択中オブジェクトの TransformAnimation のキーフレームを編集する
//   Preview / Edit : ON の間、タイムライン上の時刻のポーズでオブジェクトを表示する
//   Auto Key       : ON の間、ギズモ / Inspector で動かした姿勢を、その時刻のキーとして記録する
// ============================================================
class AnimationWindow : public EditorWindow {
public:
    const char* GetName() const override { return "Animation"; }
    void Update() override {}
    void Draw() override;

private:
    float time_ = 0.0f;
    float viewLength_ = 5.0f;         // タイムラインに表示する長さ(秒)
    bool autoKey_ = true;
    bool previewPlaying_ = false;
    bool draggingPlayhead_ = false;
    int selectedKey_ = -1;
};

} // namespace EGGEngine

#endif