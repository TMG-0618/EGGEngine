#include "EGGEngine/Renderer/PBR/MaterialGraphLibrary.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/Renderer/PBR/PBRPipeline.h"
#include "EGGEngine/TextureManager/TextureManager.h"

namespace EGGEngine {

    namespace {

        using Microsoft::WRL::ComPtr;

        std::string ReadText(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return std::string();
            std::ostringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }

        // 別スレッド用のコンパイル (エンジンの DXC (DirectXCommon) はメインスレッドで使うので、自分の分を作る)
        ComPtr<IDxcBlob> CompileSource(IDxcCompiler3* compiler, IDxcIncludeHandler* include, const std::string& source,
            const std::wstring& name, const wchar_t* profile, std::string& error) {
            DxcBuffer buffer{ source.data(), source.size(), DXC_CP_UTF8 };
            // name の場所 (EngineResources/Shaders) から #include を探す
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
        ComPtr<IDxcBlob> gVertexShader;     // Object3D.VS (どのグラフも同じなので 1 回だけ)

    } // namespace

    // ============================================================
    // MaterialGraphAsset
    // ============================================================
    bool MaterialGraphAsset::Save() {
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

    bool MaterialGraphAsset::Reload() {
        std::error_code ec;
        const std::string text = ReadText(path_);
        const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        MaterialGraph::Graph graph;
        std::string error;
        if (j.is_discarded() || !MaterialGraph::Graph::FromJson(j, graph, error)) {
            generateError_ = "読み込めませんでした : " + path_ + (error.empty() ? std::string() : " (" + error + ")");
            return false;
        }
        if (graph.domain != MaterialGraph::Domain::Material) {
            generateError_ = "マテリアルグラフではありません (ポストエフェクトのグラフです) : " + path_;
            return false;
        }
        graph_ = std::move(graph);
        unsaved_ = false;
        fileTime_ = std::filesystem::last_write_time(path_, ec);
        return true;
    }

    void MaterialGraphAsset::FillDrawParams(PBR::DrawParams& params) const {
        if (compiledHash_ == 0 || !constants_) {
            params.custom = nullptr;
            params.customConstants = 0;
            for (auto& map : params.customMaps) map = {};
            return;
        }
        params.custom = &table_;
        params.customConstants = constants_->GetGPUVirtualAddress();
        for (size_t i = 0; i < textures_.size(); ++i) params.customMaps[i] = textures_[i];
    }

    void MaterialGraphAsset::StartCompile() {
        // ルートシグネチャはメインスレッドで先に作る (別スレッドでは PSO だけ作る)
        PBRPipeline::GetRootSignature();
        compiling_ = true;
        compilingHash_ = generated_.hash;
        compilingGenerated_ = generated_;
        const std::string code = generated_.code;
        const uint64_t hash = generated_.hash;
        future_ = std::async(std::launch::async, [code, hash]() {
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
                    const std::string source = ReadText("EngineResources/Shaders/Object3D.VS.hlsl");
                    if (source.empty()) { result.error = "EngineResources/Shaders/Object3D.VS.hlsl が読めません"; return result; }
                    gVertexShader = CompileSource(compiler.Get(), include.Get(), source, L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0", result.error);
                    if (!gVertexShader) return result;
                }
                vs = gVertexShader;
            }
            ComPtr<IDxcBlob> ps = CompileSource(compiler.Get(), include.Get(), code, L"EngineResources/Shaders/MaterialGraph.PS.hlsl", L"ps_6_0", result.error);
            if (!ps) return result;
            const D3D12_SHADER_BYTECODE vsCode{ vs->GetBufferPointer(), vs->GetBufferSize() };
            const D3D12_SHADER_BYTECODE psCode{ ps->GetBufferPointer(), ps->GetBufferSize() };
            for (int hdr = 0; hdr < 2; ++hdr) {
                std::array<ComPtr<ID3D12PipelineState>, static_cast<size_t>(Model::BlendMode::kCount)> made;
                if (!Model::CreatePBRPipelineStates(vsCode, psCode, hdr != 0, made, result.error)) return result;
                for (size_t i = 0; i < made.size(); ++i) result.pipelines[hdr][i] = made[i];
            }
            result.ok = true;
            return result;
        });
    }

    void MaterialGraphAsset::CollectCompile(uint64_t frame) {
        if (!compiling_ || !future_.valid()) return;
        if (future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        CompileResult result = future_.get();
        compiling_ = false;
        if (!result.ok) {
            failedHash_ = result.hash;
            compileError_ = "シェーダーをコンパイルできませんでした\n" + result.error;
            std::printf("[MaterialGraph] %s : %s\n", path_.c_str(), result.error.c_str());
            return;
        }
        // 差し替える (古い PSO は GPU が使い終わるまで持っておく)
        MaterialGraphLibrary::Get().Retire(pipelines_, frame);
        for (int hdr = 0; hdr < 2; ++hdr) {
            for (size_t i = 0; i < pipelines_[hdr].size(); ++i) {
                pipelines_[hdr][i] = result.pipelines[hdr][i];
                table_.pipelines[hdr][i] = pipelines_[hdr][i].Get();
            }
        }
        compiledHash_ = result.hash;
        compiled_ = compilingGenerated_;
        compileError_.clear();
    }

    void MaterialGraphAsset::UpdateTextures() {
        textureError_.clear();
        for (size_t i = 0; i < textures_.size(); ++i) {
            std::string path;
            int mode = 0;
            if (i < compiled_.textureNodes.size()) {
                if (const MaterialGraph::Node* node = graph_.Find(compiled_.textureNodes[i])) {
                    path = node->texture;
                    mode = node->textureMode;
                }
            }
            // 色の画像は sRGB、それ以外 (データ・ノーマル) はリニアで読む
            const bool linear = mode != static_cast<int>(MaterialGraph::TextureMode::Color);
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

    void MaterialGraphAsset::Update(float time, uint64_t frame) {
        // ---- ファイルが外から書き換わった (エディタでいじって保存していないときは読み直さない) ----
        if (time >= nextFileCheck_) {
            nextFileCheck_ = time + 1.0f;
            std::error_code ec;
            const auto stamp = std::filesystem::last_write_time(path_, ec);
            if (!ec && stamp != fileTime_ && !unsaved_) Reload();
        }

        // ---- シェーダー (つなぎ方が変わったときだけコンパイルし直す) ----
        generated_ = MaterialGraph::Generate(graph_);
        generateError_ = generated_.ok ? std::string() : generated_.error;
        CollectCompile(frame);
        if (generated_.ok && !compiling_ && generated_.hash != compiledHash_ && generated_.hash != failedHash_) StartCompile();
        if (generated_.ok && generated_.hash == compiledHash_) compileError_.clear();

        // ---- 画像・値 (今使っているシェーダーの並びで) ----
        UpdateTextures();
        if (!constants_) {
            constants_ = DirectXCommon::GetInstance()->CreateBufferResource((sizeof(MaterialGraph::Constants) + 255) & ~size_t(255));
            constants_->SetName(L"MaterialGraphConstants");
            constants_->Map(0, nullptr, reinterpret_cast<void**>(&mapped_));
            *mapped_ = MaterialGraph::Constants{};
        }
        MaterialGraph::FillConstants(graph_, compiled_, *mapped_);
        mapped_->time[0] = time;
        mapped_->time[1] = std::sin(time);
        mapped_->time[2] = std::cos(time);
        mapped_->time[3] = 0.0f;

        error_ = !generateError_.empty() ? generateError_ : (!compileError_.empty() ? compileError_ : textureError_);
    }

    // ============================================================
    // MaterialGraphLibrary
    // ============================================================
    MaterialGraphLibrary& MaterialGraphLibrary::Get() {
        static MaterialGraphLibrary instance;
        return instance;
    }

    MaterialGraphAsset* MaterialGraphLibrary::Acquire(const std::string& rawPath) {
        if (rawPath.empty()) return nullptr;
        const std::string path = std::filesystem::path(rawPath).generic_string();
        if (auto it = assets_.find(path); it != assets_.end()) return it->second.get();
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) return nullptr;
        auto asset = std::make_unique<MaterialGraphAsset>();
        asset->path_ = path;
        if (!asset->Reload()) {
            std::printf("[MaterialGraph] %s\n", asset->generateError_.c_str());
            return nullptr;
        }
        MaterialGraphAsset* raw = asset.get();
        assets_[path] = std::move(asset);
        return raw;
    }

    MaterialGraphAsset* MaterialGraphLibrary::Create(const std::string& rawPath) {
        const std::string path = std::filesystem::path(rawPath).generic_string();
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) return Acquire(path);
        auto asset = std::make_unique<MaterialGraphAsset>();
        asset->path_ = path;
        asset->graph_ = MaterialGraph::Graph::MakeDefault();
        if (!asset->Save()) return nullptr;
        MaterialGraphAsset* raw = asset.get();
        assets_[path] = std::move(asset);
        return raw;
    }

    std::vector<std::string> MaterialGraphLibrary::ListFiles() {
        std::vector<std::string> files;
        std::error_code ec;
        const std::string ext = MaterialGraph::kFileExtension;
        for (std::filesystem::recursive_directory_iterator it("resources", ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string file = it->path().generic_string();
            if (file.size() > ext.size() && file.compare(file.size() - ext.size(), ext.size(), ext) == 0) files.push_back(file);
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    void MaterialGraphLibrary::Remove(const std::string& rawPath) {
        const std::string path = std::filesystem::path(rawPath).generic_string();
        auto it = assets_.find(path);
        if (it == assets_.end()) return;
        if (it->second->future_.valid()) it->second->future_.wait();
        retiredAssets_.push_back({ DirectXCommon::GetInstance()->GetFrameCount(), std::move(it->second) });
        assets_.erase(it);
    }

    void MaterialGraphLibrary::Retire(std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, PBR::CustomPipelines::kMaxBlendModes>(&pipelines)[2], uint64_t frame) {
        Grave grave;
        grave.frame = frame;
        bool any = false;
        for (int hdr = 0; hdr < 2; ++hdr) {
            for (size_t i = 0; i < pipelines[hdr].size(); ++i) {
                if (pipelines[hdr][i]) any = true;
                grave.pipelines[hdr][i] = std::move(pipelines[hdr][i]);
            }
        }
        if (any) graves_.push_back(std::move(grave));
    }

    void MaterialGraphLibrary::Update() {
        const uint64_t frame = DirectXCommon::GetInstance()->GetFrameCount();
        if (frame == lastFrame_) return;
        lastFrame_ = frame;
        if (!started_) {
            started_ = true;
            start_ = std::chrono::steady_clock::now();
        }
        const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - start_).count();
        for (auto& [path, asset] : assets_) asset->Update(time, frame);
        // 差し替えた古い PSO : 2 フレームたてば GPU は使い終わっている (毎フレーム GPU の終わりを待っている)
        graves_.erase(std::remove_if(graves_.begin(), graves_.end(), [frame](const Grave& g) { return frame >= g.frame + 2; }), graves_.end());
        retiredAssets_.erase(std::remove_if(retiredAssets_.begin(), retiredAssets_.end(),
            [frame](const RetiredAsset& r) { return frame >= r.frame + 2; }), retiredAssets_.end());
    }

    void MaterialGraphLibrary::Finalize() {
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
