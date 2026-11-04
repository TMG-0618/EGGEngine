#pragma once
// ============================================================
// MaterialGraphLibrary : マテリアルグラフ (MaterialGraph) の GPU 側
//
//   ・ファイル (resources/materials/*.matgraph.json) を 1 つにつき 1 回読み込んで、みんなで使う (Acquire)
//   ・グラフからシェーダーを作り、別スレッドでコンパイルして PSO にする (つなぎ方が変わったときだけ)。
//     出来上がるまでは、前のシェーダー (最初は、いつもの PBR) で描く
//   ・グラフの値 (値ノード・色・つないでいない入力) と時間は、毎フレーム定数バッファ (b6) に入れる
//   ・画像ノードの画像を読み込む (t1〜t4)
//   ・ファイルが外から書き換わったら読み直す (エディタでいじっていて、まだ保存していないときは読み直さない)
//
//   Update は更新中 (描画コマンドを積む前) に呼ぶ (画像の読み込みがエンジンのコマンドリストを即時実行するため)。
//   1 フレームに何度呼んでも、2 回目からは何もしない (SceneObjectManager と Material Graph ウィンドウの両方から呼ぶ)
// ============================================================
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Renderer/PBR/GraphAsset.h"
#include "EGGEngine/Renderer/PBR/MaterialGraph.h"
#include "EGGEngine/Renderer/PBR/PBRTypes.h"

namespace EGGEngine {

    class MaterialGraphAsset final : public GraphAsset {
    public:
        const std::string& GetPath() const override { return path_; }

        // ---- グラフ (エディタはこれを直接いじる。いじったら MarkEdited) ----
        MaterialGraph::Graph& GetGraph() override { return graph_; }
        const MaterialGraph::Graph& GetGraph() const override { return graph_; }
        void MarkEdited() override { unsaved_ = true; }
        bool HasUnsavedChanges() const override { return unsaved_; }
        bool Save() override;               // ファイルに書く
        bool Reload() override;             // ファイルから読み直す (いじった物は捨てる)

        // ---- 状態 ----
        bool IsReady() const { return compiledHash_ != 0; }            // グラフのシェーダーで描ける
        bool IsCompiling() const override { return compiling_; }
        bool IsUpToDate() const override { return generated_.ok && generated_.hash == compiledHash_; }
        // 直近のエラー (グラフが作れない・コンパイルできない・画像が無い)。無ければ空
        const std::string& GetError() const override { return error_; }
        const MaterialGraph::Generated& GetGenerated() const { return generated_; }

        // ---- 描画 ----
        // params にグラフのシェーダー・値・画像を入れる (まだコンパイルできていなければ、いつもの PBR で描くように空にする)
        void FillDrawParams(PBR::DrawParams& params) const;

    private:
        friend class MaterialGraphLibrary;
        struct CompileResult {
            uint64_t hash = 0;
            bool ok = false;
            std::string error;
            std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, PBR::CustomPipelines::kMaxBlendModes> pipelines[2];
        };

        void Update(float time, uint64_t frame);
        void StartCompile();
        void CollectCompile(uint64_t frame);
        void UpdateTextures();

        std::string path_;
        MaterialGraph::Graph graph_;
        MaterialGraph::Generated generated_;
        bool unsaved_ = false;
        std::filesystem::file_time_type fileTime_{};
        float nextFileCheck_ = 0.0f;

        // シェーダー
        uint64_t compiledHash_ = 0;
        uint64_t compilingHash_ = 0;
        uint64_t failedHash_ = 0;                   // コンパイルできなかったシェーダー (同じ物を何度もコンパイルしない)
        MaterialGraph::Generated compiled_;         // 今使っているシェーダーの、値・画像の並び
        MaterialGraph::Generated compilingGenerated_;
        bool compiling_ = false;
        std::future<CompileResult> future_;
        std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, PBR::CustomPipelines::kMaxBlendModes> pipelines_[2];
        PBR::CustomPipelines table_;
        std::string generateError_, compileError_, textureError_, error_;

        // 値 (定数バッファ)
        Microsoft::WRL::ComPtr<ID3D12Resource> constants_;
        MaterialGraph::Constants* mapped_ = nullptr;

        // 画像
        std::array<D3D12_GPU_DESCRIPTOR_HANDLE, MaterialGraph::kMaxTextures> textures_{};
        std::array<std::string, MaterialGraph::kMaxTextures> loadedTextures_;
    };

    class MaterialGraphLibrary {
    public:
        static MaterialGraphLibrary& Get();

        // path のグラフ (無ければ読み込む)。ファイルが無い・読めないなら nullptr
        MaterialGraphAsset* Acquire(const std::string& path);
        // 新しいグラフを path に作って保存する (もうあれば、それを返す)
        MaterialGraphAsset* Create(const std::string& path);
        // resources/materials の中のグラフのファイル
        static std::vector<std::string> ListFiles();
        // path のグラフを手放す (ファイルを消すとき)。GPU が使い終わるまで (2 フレーム) 待ってから本当に消す
        void Remove(const std::string& path);

        // 毎フレーム (更新中に) 呼ぶ。1 フレームに 2 回目以降は何もしない
        void Update();

        // エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ
        void Finalize();

    private:
        MaterialGraphLibrary() = default;
        struct Grave {
            uint64_t frame;
            std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, PBR::CustomPipelines::kMaxBlendModes> pipelines[2];
        };
        void Retire(std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, PBR::CustomPipelines::kMaxBlendModes>(&pipelines)[2], uint64_t frame);
        friend class MaterialGraphAsset;

        std::map<std::string, std::unique_ptr<MaterialGraphAsset>> assets_;
        std::vector<Grave> graves_;     // 差し替えた古い PSO (GPU が使い終わるまで待ってから消す)
        struct RetiredAsset { uint64_t frame; std::unique_ptr<MaterialGraphAsset> asset; };
        std::vector<RetiredAsset> retiredAssets_;   // Remove したグラフ (定数バッファ・PSO を GPU が使い終わるまで持つ)
        uint64_t lastFrame_ = UINT64_MAX;
        bool started_ = false;
        std::chrono::steady_clock::time_point start_{};
    };

} // namespace EGGEngine
