#pragma once
// ============================================================
// BehaviorTreeEditorWindow : ノードベースのビヘイビアツリーエディタ
//
//   キャンバス(右)
//     ・中ボタンドラッグ / Alt + 左ドラッグ : パン       ・ホイール : ズーム
//     ・ノードを左ドラッグ : 移動(Ctrl でグリッドスナップ)
//     ・ノード右端のピン(青い丸)から、別ノード左端のピン(白い丸)へドラッグ : 接続
//     ・右クリック(空き) : ノード追加   右クリック(ノード / リンク) : 削除など
//     ・Delete : 選択中のノード / リンクを削除
//     ・リンク上のラベル : 重み(選ばれる確率)と、IfIntent の分岐条件
//
//   サイドパネル(左) : ツリーの選択・保存 / 狙い(Intent)の追加 / 選択ノードの設定 / Dry Run
// ============================================================
#ifdef EGG_EDITOR

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "EditorWindow.h"
#include "externals/imgui/imgui.h"
#include "EGGEngine/AI/BehaviorTreeData.h"
#include "EGGEngine/AI/BehaviorTreeRunner.h"

namespace EGGEngine {

    class BehaviorTreeEditorWindow : public EditorWindow {
    public:
        BehaviorTreeEditorWindow();

        const char* GetName() const override { return "Behavior Tree"; }
        void Update() override {}
        void Draw() override;

    private:
        // ---- アセット ----
        void RefreshAssetList();
        bool LoadAsset(const std::string& name);
        void NewAsset(const std::string& name);
        void SaveAsset();
        void RequestAction(std::function<void()> action);   // 未保存の変更があれば確認してから実行
        void RunPending();

        // ---- UI ----
        void DrawSidePanel();
        void DrawAssetSection();
        void DrawIntentSection();
        void DrawInspectorSection();
        void DrawDryRunSection();
        void DrawCanvas();
        void DrawNode(ImDrawList* dl, const AI::BTNode& n);
        void DrawLink(ImDrawList* dl, const AI::BTLink& l);
        void DrawUnsavedPopup();

        // ---- キャンバス座標 ----
        ImVec2 ToScreen(const ImVec2& canvasPos) const;
        ImVec2 ToCanvas(const ImVec2& screenPos) const;
        void NodeRect(const AI::BTNode& n, ImVec2& mn, ImVec2& mx) const;
        ImVec2 InPin(const AI::BTNode& n) const;
        ImVec2 OutPin(const AI::BTNode& n) const;
        bool LinkPoints(const AI::BTLink& l, ImVec2 p[4]) const;

        // ---- ヒットテスト(0 = 何も無し) ----
        uint32_t HitOutputPin(const ImVec2& mouse) const;
        uint32_t HitNode(const ImVec2& mouse) const;
        uint32_t HitLink(const ImVec2& mouse) const;

        // ---- 表示用 ----
        float LinkPercent(const AI::BTLink& l) const;
        std::string LinkLabel(const AI::BTLink& l) const;
        std::string NodeSummary(const AI::BTNode& n) const;
        void DeleteSelection();

        // ---- Dry Run ----
        AI::BehaviorTreeRunner::AssetLoader MakeLoader();
        void RunTickOnce();
        void RunSimulation(int runs);

        // ---- 状態 ----
        AI::BTAsset asset_;
        std::string assetName_;
        bool dirty_ = false;
        bool firstDraw_ = true;
        std::vector<std::string> assetFiles_;

        char newNameBuf_[64] = "NewTree";
        char newIntentBuf_[64] = "";

        // キャンバス
        ImVec2 canvasMin_{ 0, 0 };
        ImVec2 canvasMax_{ 0, 0 };
        ImVec2 pan_{ 40.0f, 40.0f };
        float zoom_ = 1.0f;

        uint32_t selectedNode_ = 0;
        uint32_t selectedLink_ = 0;
        uint32_t draggingNode_ = 0;
        ImVec2 dragOffset_{ 0, 0 };
        bool linking_ = false;
        uint32_t linkFrom_ = 0;

        // 右クリックメニュー
        ImVec2 contextPos_{ 0, 0 };
        uint32_t contextNode_ = 0;
        uint32_t contextLink_ = 0;

        // 未保存確認
        std::function<void()> pendingAction_;
        bool openUnsavedPopup_ = false;

        // Dry Run
        int dryRuns_ = 1000;
        std::string dryIntent_;
        std::vector<std::string> dryLines_;
        std::vector<uint32_t> lastTrace_;
        std::map<std::string, std::unique_ptr<AI::BTAsset>> subCache_;
    };

} // namespace EGGEngine

#endif