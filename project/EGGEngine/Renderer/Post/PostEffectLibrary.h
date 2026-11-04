#pragma once
// ============================================================
// PostEffectLibrary : ポストエフェクトグラフ (.postfx.json) の GPU 側
//
//   ・ファイル (resources/posteffects/*.postfx.json) を 1 つにつき 1 回読み込んで、みんなで使う (Acquire)
//   ・グラフからピクセルシェーダーを作り、別スレッドでコンパイルして PSO にする (つなぎ方が変わったときだけ)。
//     出来上がるまでは、そのエフェクトは掛けない (前に出来ていた物があればそれで描く)
//   ・画像ノードの画像を読み込む (t3〜t6)
//   ・ファイルが外から書き換わったら読み直す (エディタでいじっていて、まだ保存していないときは読み直さない)
//
//   描くのは ScreenEffects (今の画面にエフェクトを順に掛ける)。値 (グラフの値・コンポーネントの強さ) は描くときに入れる
//   Update は更新中 (描画コマンドを積む前) に呼ぶ。1 フレームに何度呼んでも、2 回目からは何もしない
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

namespace EGGEngine {

    class PostEffectAsset final : public GraphAsset {
    public:
        const std::string& GetPath() const override { return path_; }

        // ---- グラフ (エディタはこれを直接いじる。いじったら MarkEdited) ----
        MaterialGraph::Graph& GetGraph() override { return graph_; }
        const MaterialGraph::Graph& GetGraph() const override { return graph_; }
        void MarkEdited() override { unsaved_ = true; }
        bool HasUnsavedChanges() const override { return unsaved_; }
        bool Save() override;
        bool Reload() override;

        // ---- 状態 ----
        bool IsReady() const { return pipeline_ != nullptr; }          // 描ける (シェーダーが出来ている)
        bool IsCompiling() const override { return compiling_; }
        bool IsUpToDate() const override { return generated_.ok && generated_.hash == compiledHash_; }
        const std::string& GetError() const override { return error_; }

        // ---- 描画 (ScreenEffects が使う) ----
        ID3D12PipelineState* GetPipeline() const { return pipeline_.Get(); }
        // 今使っているシェーダーの並びで、グラフの値を v[kMaxSlots][4] に入れる
        void FillSlots(float (*v)[4]) const;
        // 画像ノードの画像 (無い所は ptr = 0)
        const std::array<D3D12_GPU_DESCRIPTOR_HANDLE, MaterialGraph::kMaxPostTextures>& GetTextures() const { return textures_; }
        bool UsesDepth() const { return compiled_.usesDepth; }
        bool UsesMask() const { return compiled_.usesMask; }

    private:
        friend class PostEffectLibrary;
        struct CompileResult {
            uint64_t hash = 0;
            bool ok = false;
            std::string error;
            Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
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

        uint64_t compiledHash_ = 0;
        uint64_t compilingHash_ = 0;
        uint64_t failedHash_ = 0;
        MaterialGraph::Generated compiled_;
        MaterialGraph::Generated compilingGenerated_;
        bool compiling_ = false;
        std::future<CompileResult> future_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
        std::string generateError_, compileError_, textureError_, error_;

        std::array<D3D12_GPU_DESCRIPTOR_HANDLE, MaterialGraph::kMaxPostTextures> textures_{};
        std::array<std::string, MaterialGraph::kMaxPostTextures> loadedTextures_;
    };

    class PostEffectLibrary {
    public:
        static PostEffectLibrary& Get();

        // path のグラフ (無ければ読み込む)。ファイルが無い・読めない・ポストエフェクトのグラフでないなら nullptr
        PostEffectAsset* Acquire(const std::string& path);
        // 新しいグラフを path に作って保存する (もうあれば、それを返す)
        PostEffectAsset* Create(const std::string& path);
        // resources の中のポストエフェクトのグラフのファイル
        static std::vector<std::string> ListFiles();
        // path のグラフを手放す (ファイルを消すとき)。GPU が使い終わるまで (2 フレーム) 待ってから本当に消す
        void Remove(const std::string& path);

        // 毎フレーム (更新中に) 呼ぶ。1 フレームに 2 回目以降は何もしない
        void Update();
        // グラフの時間 (秒。Update で進む)
        float GetTime() const { return time_; }

        // エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ
        void Finalize();

    private:
        PostEffectLibrary() = default;
        friend class PostEffectAsset;
        struct Grave {
            uint64_t frame;
            Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
        };
        void Retire(Microsoft::WRL::ComPtr<ID3D12PipelineState>& pipeline, uint64_t frame);

        std::map<std::string, std::unique_ptr<PostEffectAsset>> assets_;
        std::vector<Grave> graves_;
        struct RetiredAsset { uint64_t frame; std::unique_ptr<PostEffectAsset> asset; };
        std::vector<RetiredAsset> retiredAssets_;   // Remove したグラフ (PSO を GPU が使い終わるまで持つ)
        uint64_t lastFrame_ = UINT64_MAX;
        bool started_ = false;
        std::chrono::steady_clock::time_point start_{};
        float time_ = 0.0f;
    };

} // namespace EGGEngine
