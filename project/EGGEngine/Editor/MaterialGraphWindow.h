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
//   ・いじった物はすぐシーンに出る (同じグラフを使っているオブジェクト全部)。「すぐ保存」がオンなら、少し待ってファイルに書く
// ============================================================
#ifdef EGG_EDITOR

#include <memory>
#include <string>
#include <vector>

#include "EditorWindow.h"
#include "externals/imgui/imgui.h"
#include "EGGEngine/Renderer/PBR/MaterialGraph.h"

namespace EGGEngine {

    class MaterialGraphAsset;

    class MaterialGraphWindow : public EditorWindow {
    public:
        MaterialGraphWindow();
        ~MaterialGraphWindow() override;

        const char* GetName() const override { return "Material Graph"; }
        void Update() override;
        void Draw() override;
        void Finalize() override;       // プレビューの描画先・モデル・定数バッファを手放す

    private:
        struct Preview;

        // ---- グラフ ----
        void FollowSelection();
        void OpenAsset(const std::string& path);
        void AssignToSelected(const std::string& path);
        std::string SelectedGraphPath(bool* hasMaterial = nullptr) const;
        std::string NewGraphPath(const std::string& baseName) const;
        void Edited();          // グラフをいじった (シーンに出る。すぐ保存なら少し待って保存)

        // ---- 左のパネル ----
        void DrawSidePanel();
        void DrawPreview();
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
        std::string InputValueText(const MaterialGraph::Node& node, int input) const;

        MaterialGraphAsset* asset_ = nullptr;
        std::string assetPath_;
        uint32_t followedObject_ = 0xFFFFFFFFu;
        std::string followedGraph_;
        std::vector<std::string> files_;
        std::vector<std::string> images_;
        bool autoSave_ = true;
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
