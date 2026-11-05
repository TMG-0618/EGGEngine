#pragma once
// ============================================================
// MaterialGraphWindow : マテリアルグラフのエディタ (メニューの「Window」→「Material Graph」)
//
//   ・選んでいるオブジェクトの Material の graph を開く (オブジェクトを選び直すと、そのグラフに切り替わる)
//     graph が無ければ「新しいグラフを作って付ける」/ 今あるグラフを選んで付ける (Material が無ければ足す)
//   ・左 : プレビュー (球 / 立方体。ドラッグで回す)・グラフの選択と保存・選んでいるノードの値
//          (何も選んでいないときは「マテリアル出力」の値 = 色・金属・粗さ・発光などを、ノード無しでもいじれる)
//   ・右 : キャンバス
//       ノードの右の丸 (出力) から、別のノードの左の丸 (入力) へドラッグ : つなぐ (入力からドラッグしてもよい)
//       つながっている入力の丸をドラッグ : 線を外して、つなぎ直す
//       右クリック (空き) : ノードを足す   右クリック (ノード / 線) : 消す・複製
//       Delete : 選んでいるノード / 線を消す   中ボタン / Alt + 左ドラッグ : 動かす   ホイール : 拡大縮小
//       空いている所を左ドラッグ : 四角で囲んだノードを選ぶ   Shift + クリック : 範囲の角を止める → 次のクリックまでを選ぶ
//       Ctrl + クリック : ノードを選ぶ / 外す (いくつも選べる)   選んだノードは、まとめて動かす・消す
//       Ctrl+Z / Ctrl+Y : 元に戻す / やり直す   Ctrl+C / Ctrl+V : コピー / 貼り付け (マウスの所へ)   Ctrl+A : 全部選ぶ
//   ・いじった物はすぐシーンに出る (同じグラフを使っているオブジェクト全部)。「すぐ保存」がオンなら、少し待ってファイルに書く
//
//   同じウィンドウで、ポストエフェクトグラフ (メニューの「Window」→「Post Effect Graph」) も作る・いじる (domain が PostEffect)
//   ・選んでいるオブジェクトの PostEffect コンポーネントの graph を開く (無ければ「画面全体に付ける」「このオブジェクトだけに付ける」)
//   ・プレビュー : 今の Game View の画面 (エフェクトを掛ける前) に、このグラフを画面全体として掛けた物
//
//   グラフのファイルを消す : 左の「消す…」(開いているグラフ) / Project ウィンドウの右クリック「グラフを消す」。
//     ファイルは Windows のごみ箱へ移す (ごみ箱から戻せる)。今のシーンの Material / PostEffect で使っていれば、graph を空にする
// ============================================================
#ifdef EGG_EDITOR

#include <memory>
#include <string>
#include <vector>

#include "EditorWindow.h"
#include "EditHistory.h"
#include "externals/imgui/imgui.h"
#include "EGGEngine/Renderer/PBR/MaterialGraph.h"

namespace EGGEngine {

    class GraphAsset;

    class MaterialGraphWindow : public EditorWindow {
    public:
        explicit MaterialGraphWindow(MaterialGraph::Domain domain = MaterialGraph::Domain::Material);
        ~MaterialGraphWindow() override;

        const char* GetName() const override { return domain_ == MaterialGraph::Domain::PostEffect ? "Post Effect Graph" : "Material Graph"; }
        void Update() override;
        void Draw() override;
        void Finalize() override;       // プレビューの描画先・モデル・定数バッファを手放す

        // ---- グラフのファイルを消す (Project ウィンドウからも使う) ----
        // マテリアルグラフ (.matgraph.json) / ポストエフェクトグラフ (.postfx.json) のファイルか
        static bool IsGraphFile(const std::string& path);
        // 今のシーンで、このグラフを使っている Material / PostEffect の数
        static int CountGraphUses(const std::string& path);
        // ごみ箱へ移し、読み込んでいたグラフを手放し、今のシーンの Material / PostEffect の graph を空にする。失敗したら false
        static bool DeleteGraphFile(const std::string& path, std::string& error);
        // 消す前の確認のダイアログ。ImGui::OpenPopup(popupId) した後、同じ所で毎フレーム呼ぶ。消したら true
        static bool DrawDeleteGraphPopup(const char* popupId, const std::string& path, std::string& error);

    private:
        struct Preview;

        // ---- グラフ ----
        void FollowSelection();
        void OpenAsset(const std::string& path);
        void AssignToSelected(const std::string& path, bool objectScope = false);
        std::string SelectedGraphPath(bool* hasComponent = nullptr) const;
        std::string NewGraphPath(const std::string& baseName) const;
        void Edited();          // グラフをいじった (シーンに出る。すぐ保存なら少し待って保存)
        void DropIfRemoved();   // 開いているグラフが消されていたら、開いていない状態にする

        // ---- 左のパネル ----
        void DrawSidePanel();
        void DrawPreview();
        void DrawPostPreview();
        // グラフの種類ごとの違い
        bool IsPost() const { return domain_ == MaterialGraph::Domain::PostEffect; }
        const char* ComponentType() const { return IsPost() ? "PostEffect" : "Material"; }
        GraphAsset* AcquireAsset(const std::string& path) const;
        GraphAsset* CreateAsset(const std::string& path) const;
        std::vector<std::string> ListAssetFiles() const;
        void DrawAssetSection();
        void DrawNodeInspector();
        bool DrawInputValue(MaterialGraph::Node& node, int input);
        bool DrawTextureField(MaterialGraph::Node& node);

        // ---- キャンバス ----
        void DrawCanvas();
        void DrawNode(ImDrawList* dl, const MaterialGraph::Node& node);
        void DrawLink(ImDrawList* dl, const MaterialGraph::Link& link);
        ImVec2 ToScreen(const ImVec2& canvasPos) const;
        ImVec2 ToCanvas(const ImVec2& screenPos) const;
        float NodeHeight(const MaterialGraph::Node& node) const;
        void NodeRect(const MaterialGraph::Node& node, ImVec2& min, ImVec2& max) const;
        ImVec2 InputPin(const MaterialGraph::Node& node, int pin) const;
        ImVec2 OutputPin(const MaterialGraph::Node& node, int pin) const;
        bool HitInputPin(const ImVec2& mouse, uint32_t& node, int& pin) const;
        bool HitOutputPin(const ImVec2& mouse, uint32_t& node, int& pin) const;
        uint32_t HitNode(const ImVec2& mouse) const;
        uint32_t HitLink(const ImVec2& mouse) const;
        void DeleteSelection();
        // ---- いくつも選ぶ・元に戻す・コピー ----
        bool IsSelected(uint32_t id) const;
        void SelectOnly(uint32_t id);
        void ClearSelection();
        void SelectInRect(const ImVec2& mn, const ImVec2& mx, bool add);
        void SelectAll();
        void HandleShortcuts();
        void CopySelection();
        void PasteClipboard();
        void Undo();
        void Redo();
        void TrackHistory();
        std::string InputValueText(const MaterialGraph::Node& node, int input) const;

        MaterialGraph::Domain domain_ = MaterialGraph::Domain::Material;
        GraphAsset* asset_ = nullptr;
        std::string assetPath_;
        uint32_t followedObject_ = 0xFFFFFFFFu;
        std::string followedGraph_;
        std::vector<std::string> files_;
        std::vector<std::string> images_;
        bool autoSave_ = true;
        std::string deletePath_;        // 消す確認をしているグラフ
        std::string deleteError_;
        bool deleteRequested_ = false;  // 一覧の右クリックから「消す」を選んだ (一覧を閉じてから確認を出す)
        float saveTimer_ = -1.0f;

        // キャンバス
        ImVec2 canvasMin_{ 0, 0 };
        ImVec2 canvasMax_{ 0, 0 };
        ImVec2 pan_{ 40.0f, 40.0f };
        float zoom_ = 1.0f;
        uint32_t selectedNode_ = 0;
        uint32_t selectedLink_ = 0;
        uint32_t draggingNode_ = 0;
        ImVec2 dragOffset_{ 0, 0 };
        std::vector<uint32_t> selection_;           // 選んでいるノード (いくつでも。selectedNode_ はその中の、右に値を出す 1 つ)
        std::vector<ImVec2> dragOrigins_;           // まとめて動かす : 動かし始めたときの selection_ の位置
        CanvasRangeSelect range_;
        EditHistory<MaterialGraph::Graph> history_;
        std::string historyPath_;                   // 履歴を取っているグラフ (変わったら履歴を消す)
        bool linking_ = false;
        bool linkFromOutput_ = true;
        uint32_t linkNode_ = 0;
        int linkPin_ = 0;
        ImVec2 contextPos_{ 0, 0 };
        uint32_t contextNode_ = 0;
        uint32_t contextLink_ = 0;
        bool centerRequested_ = true;

        // プレビュー
        std::unique_ptr<Preview> preview_;
        int previewShape_ = 0;          // 0 = 球、1 = 立方体
        float previewYaw_ = 30.0f;
        float previewPitch_ = 15.0f;
        bool previewSpin_ = true;
    };

} // namespace EGGEngine

#endif
