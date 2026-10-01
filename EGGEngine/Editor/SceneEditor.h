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

} // namespace EGGEngine

#endif