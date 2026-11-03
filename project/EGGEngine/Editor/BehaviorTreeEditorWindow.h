#pragma once
// ============================================================
// BehaviorTreeEditorWindow : ノードベースのビヘイビアツリーエディタ
//
//   キャンバス(右)
//     ・中ボタンドラッグ / Alt + 左ドラッグ : パン       ・ホイール : ズーム
//     ・ノードを左ドラッグ : 移動(Ctrl でグリッドスナップ)
//     ・ノード右端のピン(青い丸)から、別ノード左端のピン(白い丸)へドラッグ : 接続 (ツリーの親子)
//     ・値ノード右上のピン(黄色)から、ノード左側の入力ピン(黄色の小さい丸)へドラッグ : 値をつなぐ
//       (つながっている入力ピンをドラッグすると、つなぎ直し / 外す)
//     ・右クリック(空き) : ノード追加 (ツリー / 値)   右クリック(ノード / リンク) : 削除など
//     ・Delete : 選択中のノード / リンク / 値のリンクを削除
//     ・リンク上のラベル : 重み(選ばれる確率)と、IfIntent / IfDifficulty / IfValue の分岐条件
//     ・値ノードの下の行 : 最後に計算した値 (Dry Run の Tick Once、または Play 中の Live)
//
//   サイドパネル(左) : ツリーの選択・保存 / 狙い(Intent)の追加 / 選択ノードの設定 / Dry Run / Live (Play 中の値)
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

    class BehaviorTreeAgent;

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
        void DrawDifficultySection();
        void DrawInspectorSection();
        void DrawNodeSettings(AI::BTNode& n);
        void DrawInputsSection(AI::BTNode& n);
        void DrawDryRunSection();
        void DrawLiveSection();
        bool EditValue(const char* id, AI::BTValue& v, bool allowNone);
        void DrawCanvas();
        void DrawNode(ImDrawList* dl, const AI::BTNode& n);
        void DrawLink(ImDrawList* dl, const AI::BTLink& l);
        void DrawDataLink(ImDrawList* dl, const AI::BTDataLink& l);
        void DrawUnsavedPopup();

        // ---- キャンバス座標 ----
        ImVec2 ToScreen(const ImVec2& canvasPos) const;
        ImVec2 ToCanvas(const ImVec2& screenPos) const;
        float NodeWidth(const AI::BTNode& n) const;
        float NodeBaseHeight(const AI::BTNode& n) const;     // 入力ピンの行より上の高さ
        float NodeHeight(const AI::BTNode& n) const;
        void NodeRect(const AI::BTNode& n, ImVec2& mn, ImVec2& mx) const;
        ImVec2 InPin(const AI::BTNode& n) const;
        ImVec2 OutPin(const AI::BTNode& n) const;
        ImVec2 ValueOutPin(const AI::BTNode& n) const;      // 値ノードの出力
        ImVec2 PortPin(const AI::BTNode& n, size_t index) const;
        bool LinkPoints(const AI::BTLink& l, ImVec2 p[4]) const;
        bool DataLinkPoints(const AI::BTDataLink& l, ImVec2 p[4]) const;

        // ---- ヒットテスト(0 = 何も無し) ----
        uint32_t HitOutputPin(const ImVec2& mouse) const;
        uint32_t HitValueOutPin(const ImVec2& mouse) const;
        bool HitInputPort(const ImVec2& mouse, uint32_t& node, std::string& port) const;
        uint32_t HitNode(const ImVec2& mouse) const;
        uint32_t HitLink(const ImVec2& mouse) const;
        uint32_t HitDataLink(const ImVec2& mouse) const;

        // ---- 表示用 ----
        float LinkPercent(const AI::BTLink& l) const;
        std::string LinkLabel(const AI::BTLink& l) const;
        std::string NodeSummary(const AI::BTNode& n) const;
        void DeleteSelection();
        void AddNodeAt(AI::NodeType type, const std::string& op, const ImVec2& canvasPos);
        void DrawAddNodeMenu();
        std::string ValueText(uint32_t nodeId) const;        // 表示する値 (Live か Dry Run)。無ければ空
        const std::map<uint32_t, AI::BTValue>* ShownValues() const;
        const std::map<uint32_t, std::string>* ShownErrors() const;
        const std::vector<uint32_t>& ShownTrace() const;
        BehaviorTreeAgent* LiveAgent() const;          // Live で見ているエージェント (いなければ nullptr)
        std::vector<std::string> KnownVariables() const;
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
        char newDifficultyBuf_[64] = "";

        // キャンバス
        ImVec2 canvasMin_{ 0, 0 };
        ImVec2 canvasMax_{ 0, 0 };
        ImVec2 pan_{ 40.0f, 40.0f };
        float zoom_ = 1.0f;

        uint32_t selectedNode_ = 0;
        uint32_t selectedLink_ = 0;
        uint32_t selectedDataLink_ = 0;
        uint32_t draggingNode_ = 0;
        ImVec2 dragOffset_{ 0, 0 };
        bool linking_ = false;
        uint32_t linkFrom_ = 0;
        bool dataLinking_ = false;      // 値ノードの出力からドラッグ中
        uint32_t dataFrom_ = 0;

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
        std::string dryDifficulty_;     // Dry Run で使う難易度 (空 = 今の難易度 DifficultyManager)
        std::vector<std::string> dryLines_;
        std::vector<uint32_t> lastTrace_;
        std::map<uint32_t, AI::BTValue> dryValues_;
        std::map<uint32_t, std::string> dryErrors_;

        // Live (Play 中のエージェントの値を見る)
        bool liveEnabled_ = true;
        uint32_t liveObject_ = 0;       // 見ているエージェントのオブジェクトの id (0 = 最初の物)
        std::map<std::string, std::unique_ptr<AI::BTAsset>> subCache_;
    };

} // namespace EGGEngine

#endif