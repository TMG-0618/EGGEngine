#include "EGGEngine/Renderer/Post/PostEffectLibrary.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Renderer/Post/ScreenEffects.h"
#include "EGGEngine/TextureManager/TextureManager.h"

namespace EGGEngine {

    namespace {

        using Microsoft::WRL::ComPtr;
        namespace MG = MaterialGraph;

        std::string ReadText(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return std::string();
            std::ostringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }

        // 別スレッド用のコンパイル (エンジンの DXC はメインスレッドで使うので、自分の分を作る)
        ComPtr<IDxcBlob> CompileSource(IDxcCompiler3* compiler, IDxcIncludeHandler* include, const std::string& source,
            const std::wstring& name, const wchar_t* profile, std::string& error) {
            DxcBuffer buffer{ source.data(), source.size(), DXC_CP_UTF8 };
            LPCWSTR arguments[] = { name.c_str(), L"-E", L"main", L"-T", profile, L"-Zpr", L"-O3", L"-I", L"EngineResources/Shaders" };
            ComPtr<IDxcResult> result;
            if (FAILED(compiler->Compile(&buffer, arguments, _countof(arguments), include, IID_PPV_ARGS(&result))) || !result) {
                error = "シェーダーのコンパイラーを動かせませんでした";
                return nullptr;
            }
            HRESULT status = S_OK;
            result->GetStatus(&status);
            ComPtr<IDxcBlobUtf8> errors;
            result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
            if (FAILED(status)) {
                error = errors && errors->GetStringLength() > 0 ? std::string(errors->GetStringPointer()) : std::string("コンパイルできませんでした");
                return nullptr;
            }
            ComPtr<IDxcBlob> blob;
            result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&blob), nullptr);
            if (!blob) error = "コンパイルの結果がありません";
            return blob;
        }

        std::mutex gVertexMutex;
        ComPtr<IDxcBlob> gVertexShader;     // PostFullscreen.VS (どのグラフも同じなので 1 回だけ)

        bool EndsWith(const std::string& text, const std::string& suffix) {
            return text.size() > suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
        }

    } // namespace

    // ============================================================
    // PostEffectAsset
    // ============================================================
    bool PostEffectAsset::Save() {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path_).parent_path(), ec);
        std::ofstream out(path_, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << graph_.ToJson().dump(4) << "\n";
        out.close();
        unsaved_ = false;
        fileTime_ = std::filesystem::last_write_time(path_, ec);
        return true;
    }

    bool PostEffectAsset::Reload() {
        std::error_code ec;
        const std::string text = ReadText(path_);
        const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        MG::Graph graph;
        std::string error;
        if (j.is_discarded() || !MG::Graph::FromJson(j, graph, error)) {
            generateError_ = "読み込めませんでした : " + path_ + (error.empty() ? std::string() : " (" + error + ")");
            return false;
        }
        if (graph.domain != MG::Domain::PostEffect) {
            generateError_ = "ポストエフェクトのグラフではありません (マテリアルグラフです) : " + path_;
            return false;
        }
        graph_ = std::move(graph);
        unsaved_ = false;
        fileTime_ = std::filesystem::last_write_time(path_, ec);
        return true;
    }

    void PostEffectAsset::FillSlots(float (*v)[4]) const {
        MG::FillSlots(graph_, compiled_, v);
    }

    void PostEffectAsset::StartCompile() {
        // ルートシグネチャはメインスレッドで先に作る (別スレッドでは PSO だけ作る)
        ID3D12RootSignature* rootSignature = ScreenEffects::Get().GetRootSignature();
        compiling_ = true;
        compilingHash_ = generated_.hash;
        compilingGenerated_ = generated_;
        const std::string code = generated_.code;
        const uint64_t hash = generated_.hash;
        future_ = std::async(std::launch::async, [code, hash, rootSignature]() {
            CompileResult result;
            result.hash = hash;
            ComPtr<IDxcUtils> utils;
            ComPtr<IDxcCompiler3> compiler;
            ComPtr<IDxcIncludeHandler> include;
            if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) ||
                FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))) ||
                FAILED(utils->CreateDefaultIncludeHandler(&include))) {
                result.error = "シェーダーのコンパイラーを作れませんでした";
                return result;
            }
            ComPtr<IDxcBlob> vs;
            {
                std::lock_guard<std::mutex> lock(gVertexMutex);
                if (!gVertexShader) {
                    const std::string source = ReadText("EngineResources/Shaders/PostFullscreen.VS.hlsl");
                    if (source.empty()) { result.error = "EngineResources/Shaders/PostFullscreen.VS.hlsl が読めません"; return result; }
                    gVertexShader = CompileSource(compiler.Get(), include.Get(), source, L"EngineResources/Shaders/PostFullscreen.VS.hlsl", L"vs_6_0", result.error);
                    if (!gVertexShader) return result;
                }
                vs = gVertexShader;
            }
            ComPtr<IDxcBlob> ps = CompileSource(compiler.Get(), include.Get(), code, L"EngineResources/Shaders/PostEffectGraph.PS.hlsl", L"ps_6_0", result.error);
            if (!ps) return result;

            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = rootSignature;
            desc.InputLayout = { nullptr, 0 };
            desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
            desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.DepthStencilState.DepthEnable = FALSE;
            desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
            desc.NumRenderTargets = 1;
            desc.RTVFormats[0] = ScreenEffects::kColorFormat;
            desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            desc.SampleDesc.Count = 1;
            desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
            if (FAILED(DirectXCommon::GetInstance()->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&result.pipeline)))) {
                result.error = "パイプライン (PSO) を作れませんでした";
                return result;
            }
            result.ok = true;
            return result;
        });
    }

    void PostEffectAsset::CollectCompile(uint64_t frame) {
        if (!compiling_ || !future_.valid()) return;
        if (future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        CompileResult result = future_.get();
        compiling_ = false;
        if (!result.ok) {
            failedHash_ = result.hash;
            compileError_ = "シェーダーをコンパイルできませんでした\n" + result.error;
            std::printf("[PostEffect] %s : %s\n", path_.c_str(), result.error.c_str());
            return;
        }
        // 差し替える (古い PSO は GPU が使い終わるまで持っておく)
        PostEffectLibrary::Get().Retire(pipeline_, frame);
        pipeline_ = result.pipeline;
        compiledHash_ = result.hash;
        compiled_ = compilingGenerated_;
        compileError_.clear();
    }

    void PostEffectAsset::UpdateTextures() {
        textureError_.clear();
        for (size_t i = 0; i < textures_.size(); ++i) {
            std::string path;
            int mode = 0;
            if (i < compiled_.textureNodes.size()) {
                if (const MG::Node* node = graph_.Find(compiled_.textureNodes[i])) {
                    path = node->texture;
                    mode = node->textureMode;
                }
            }
            const bool linear = mode != static_cast<int>(MG::TextureMode::Color);
            const std::string key = path.empty() ? std::string() : path + (linear ? "|linear" : "|srgb");
            if (key == loadedTextures_[i]) {
                if (!path.empty() && textures_[i].ptr == 0) textureError_ = "画像が見つかりません : " + path;
                continue;
            }
            loadedTextures_[i] = key;
            textures_[i] = {};
            if (path.empty()) continue;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec)) {      // 無いファイルを渡すと TextureManager が assert で止まる
                textureError_ = "画像が見つかりません : " + path;
                continue;
            }
            const uint32_t texture = linear ? TextureManager::LoadLinear(path) : TextureManager::Load(path);
            textures_[i] = TextureManager::GetInstance()->GetGPUSRVHandle(texture);
        }
    }

    void PostEffectAsset::Update(float time, uint64_t frame) {
        if (time >= nextFileCheck_) {
            nextFileCheck_ = time + 1.0f;
            std::error_code ec;
            const auto stamp = std::filesystem::last_write_time(path_, ec);
            if (!ec && stamp != fileTime_ && !unsaved_) Reload();
        }

        generated_ = MG::Generate(graph_);
        generateError_ = generated_.ok ? std::string() : generated_.error;
        CollectCompile(frame);
        if (generated_.ok && !compiling_ && generated_.hash != compiledHash_ && generated_.hash != failedHash_) StartCompile();
        if (generated_.ok && generated_.hash == compiledHash_) compileError_.clear();

        UpdateTextures();
        error_ = !generateError_.empty() ? generateError_ : (!compileError_.empty() ? compileError_ : textureError_);
    }

    // ============================================================
    // PostEffectLibrary
    // ============================================================
    PostEffectLibrary& PostEffectLibrary::Get() {
        static PostEffectLibrary instance;
        return instance;
    }

    PostEffectAsset* PostEffectLibrary::Acquire(const std::string& rawPath) {
        if (rawPath.empty()) return nullptr;
        const std::string path = std::filesystem::path(rawPath).generic_string();
        if (auto it = assets_.find(path); it != assets_.end()) return it->second.get();
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) return nullptr;
        auto asset = std::make_unique<PostEffectAsset>();
        asset->path_ = path;
        if (!asset->Reload()) {
            std::printf("[PostEffect] %s\n", asset->generateError_.c_str());
            return nullptr;
        }
        PostEffectAsset* raw = asset.get();
        assets_[path] = std::move(asset);
        return raw;
    }

    PostEffectAsset* PostEffectLibrary::Create(const std::string& rawPath) {
        const std::string path = std::filesystem::path(rawPath).generic_string();
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) return Acquire(path);
        auto asset = std::make_unique<PostEffectAsset>();
        asset->path_ = path;
        asset->graph_ = MG::Graph::MakeDefault(MG::Domain::PostEffect);
        if (!asset->Save()) return nullptr;
        PostEffectAsset* raw = asset.get();
        assets_[path] = std::move(asset);
        return raw;
    }

    std::vector<std::string> PostEffectLibrary::ListFiles() {
        std::vector<std::string> files;
        std::error_code ec;
        const std::string ext = MG::kPostFileExtension;
        for (std::filesystem::recursive_directory_iterator it("resources", ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string file = it->path().generic_string();
            if (EndsWith(file, ext)) files.push_back(file);
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    void PostEffectLibrary::Remove(const std::string& rawPath) {
        const std::string path = std::filesystem::path(rawPath).generic_string();
        auto it = assets_.find(path);
        if (it == assets_.end()) return;
        if (it->second->future_.valid()) it->second->future_.wait();
        retiredAssets_.push_back({ DirectXCommon::GetInstance()->GetFrameCount(), std::move(it->second) });
        assets_.erase(it);
    }

    void PostEffectLibrary::Retire(ComPtr<ID3D12PipelineState>& pipeline, uint64_t frame) {
        if (pipeline) graves_.push_back({ frame, std::move(pipeline) });
        pipeline.Reset();
    }

    void PostEffectLibrary::Update() {
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        if (frame == lastFrame_) return;
        lastFrame_ = frame;
        if (!started_) {
            started_ = true;
            start_ = std::chrono::steady_clock::now();
        }
        time_ = std::chrono::duration<float>(std::chrono::steady_clock::now() - start_).count();
        for (auto& [path, asset] : assets_) asset->Update(time_, frame);
        graves_.erase(std::remove_if(graves_.begin(), graves_.end(), [frame](const Grave& g) { return frame >= g.frame + 2; }), graves_.end());
        retiredAssets_.erase(std::remove_if(retiredAssets_.begin(), retiredAssets_.end(),
            [frame](const RetiredAsset& r) { return frame >= r.frame + 2; }), retiredAssets_.end());
    }

    void PostEffectLibrary::Finalize() {
        for (auto& [path, asset] : assets_) {
            if (asset->future_.valid()) asset->future_.wait();
        }
        assets_.clear();
        retiredAssets_.clear();
        graves_.clear();
        {
            std::lock_guard<std::mutex> lock(gVertexMutex);
            gVertexShader.Reset();
        }
        lastFrame_ = UINT64_MAX;
    }

} // namespace EGGEngine
