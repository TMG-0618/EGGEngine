#ifdef EGG_EDITOR

#include "MaterialGraphWindow.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>

#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Component/MaterialComponent.h"
#include "EGGEngine/Component/PostEffectComponent.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Editor/FileLauncher.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/Model/PrimitiveMesh.h"
#include "EGGEngine/Renderer/PBR/Environment.h"
#include "EGGEngine/Renderer/PBR/MaterialGraphLibrary.h"
#include "EGGEngine/Renderer/PBR/PBRTypes.h"
#include "EGGEngine/Renderer/Post/PostEffectLibrary.h"
#include "EGGEngine/Renderer/Post/ScreenEffects.h"
#include "EGGEngine/Renderer/Shadow/ShadowMap.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"

// Windows のヘッダー (rpcndr.h) が「#define small char」をしているので、このファイルでは消して small を名前に使えるようにする
// (この後に Windows のヘッダーを include しないこと)
#ifdef small
#undef small
#endif

namespace EGGEngine {

    namespace {

        using Microsoft::WRL::ComPtr;
        namespace MG = MaterialGraph;

        constexpr float kNodeW = 190.0f;     // ノードの大きさ (キャンバス座標)
        constexpr float kHeaderH = 24.0f;
        constexpr float kRowH = 20.0f;
        constexpr float kPinR = 5.5f;
        constexpr float kSidePanelW = 300.0f;
        constexpr float kPreviewSize = 230.0f;

        ImU32 HeaderColor(const MG::NodeDef& def) {
            const std::string category = def.category;
            if (def.kind == MG::Kind::Output || def.kind == MG::Kind::PostOutput) return IM_COL32(150, 70, 60, 255);
            if (category == "入力") return IM_COL32(55, 110, 160, 255);
            if (category == "画面") return IM_COL32(40, 130, 140, 255);
            if (category == "エフェクト") return IM_COL32(115, 75, 150, 255);
            if (category == "計算") return IM_COL32(70, 120, 80, 255);
            return IM_COL32(130, 95, 45, 255);
        }

        bool IsOutputKind(MG::Kind kind) { return kind == MG::Kind::Output || kind == MG::Kind::PostOutput; }

        // 入力 / 出力の丸の色 (形 : 1 = 灰、2 = 緑、3 = 黄、4 = 桃、合わせる = 白)
        ImU32 PinColor(int dim) {
            switch (dim) {
            case 1: return IM_COL32(170, 170, 180, 255);
            case 2: return IM_COL32(120, 210, 120, 255);
            case 3: return IM_COL32(235, 210, 90, 255);
            case 4: return IM_COL32(230, 130, 200, 255);
            default: return IM_COL32(235, 235, 245, 255);
            }
        }

        ImVec2 Bezier(const ImVec2& a, const ImVec2& b, const ImVec2& c, const ImVec2& d, float t) {
            const float u = 1.0f - t;
            return ImVec2(u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
                u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y);
        }

        float DistToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float len2 = dx * dx + dy * dy;
            float t = len2 > 0.0f ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0f;
            t = (std::max)(0.0f, (std::min)(1.0f, t));
            const float cx = a.x + dx * t - p.x, cy = a.y + dy * t - p.y;
            return std::sqrt(cx * cx + cy * cy);
        }

        float Distance(const ImVec2& a, const ImVec2& b) {
            const float dx = a.x - b.x, dy = a.y - b.y;
            return std::sqrt(dx * dx + dy * dy);
        }

        // ファイル名に使える文字だけ (Windows の std::string のパスで化けないよう、英数字と _ - だけ)
        std::string SafeName(const std::string& raw) {
            std::string s;
            for (unsigned char c : raw) {
                if (std::isalnum(c) || c == '_' || c == '-') s.push_back(static_cast<char>(c));
            }
            return s.empty() ? std::string("Material") : s;
        }

        std::vector<std::string> ScanImages() {
            std::vector<std::string> files;
            std::error_code ec;
            for (std::filesystem::recursive_directory_iterator it("resources", ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                std::string ext = it->path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".dds" || ext == ".tga") {
                    files.push_back(it->path().generic_string());
                }
            }
            std::sort(files.begin(), files.end());
            return files;
        }

        // ノードの値を指す出力の形 (表示用。合わせる = 0)
        int OutputDim(const MG::Node& node, int pin) {
            const MG::NodeDef& def = MG::GetDef(node.kind);
            return pin < static_cast<int>(def.outputs.size()) ? def.outputs[pin].dim : 1;
        }

    } // namespace

    // ============================================================
    // プレビュー : 自分の描画先 (色 + 奥行き) に、グラフの質感の球 / 立方体を描く
    // ============================================================
    struct MaterialGraphWindow::Preview {
        static constexpr uint32_t kSize = 256;
        static constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        static constexpr float kClear[4] = { 0.12f, 0.12f, 0.14f, 1.0f };

        ComPtr<ID3D12Resource> color;
        ComPtr<ID3D12Resource> depth;
        ComPtr<ID3D12DescriptorHeap> rtvHeap;
        ComPtr<ID3D12DescriptorHeap> dsvHeap;
        D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
        D3D12_CPU_DESCRIPTOR_HANDLE dsv{};
        D3D12_GPU_DESCRIPTOR_HANDLE srv{};
        std::unique_ptr<Model> shapes[2];
        Camera camera;
        Light light;
        WorldTransform transform;
        ComPtr<ID3D12Resource> material;
        PBR::MaterialConstants* materialData = nullptr;
        bool ok = false;

        // 更新中 (描画コマンドを積む前) に呼ぶ (モデルの白い画像の読み込みが、コマンドリストを即時実行するため)
        void Create() {
            auto* dx = DirectXCommon::GetInstance();
            auto device = dx->GetDevice();
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;

            // ---- 色 ----
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = kSize;
            desc.Height = kSize;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = kFormat;
            desc.SampleDesc.Count = 1;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            D3D12_CLEAR_VALUE clear{};
            clear.Format = kFormat;
            for (int i = 0; i < 4; ++i) clear.Color[i] = kClear[i];
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear, IID_PPV_ARGS(&color)))) return;
            color->SetName(L"MaterialGraphPreview");

            // ---- 奥行き ----
            D3D12_RESOURCE_DESC depthDesc = desc;
            depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
            D3D12_CLEAR_VALUE depthClear{};
            depthClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            depthClear.DepthStencil.Depth = 1.0f;
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &depthDesc,
                D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear, IID_PPV_ARGS(&depth)))) return;
            depth->SetName(L"MaterialGraphPreviewDepth");

            // ---- RTV / DSV (エンジンのヒープは数が決まっているので、自分の分を作る) ----
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.NumDescriptors = 1;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            if (FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap)))) return;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            if (FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap)))) return;
            rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
            dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart();
            D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
            rtvDesc.Format = kFormat;
            rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            device->CreateRenderTargetView(color.Get(), &rtvDesc, rtv);
            D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
            dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
            device->CreateDepthStencilView(depth.Get(), &dsvDesc, dsv);
            srv = dx->AllocateSRV(color, kFormat);

            // ---- 形 (なめらかな球・立方体) ----
            auto make = [](const char* type) {
                PrimitiveMesh::Spec spec = PrimitiveMesh::MakeDefault(type);
                if (std::string(type) == "Sphere") {
                    spec.values["segments"] = 64.0f;
                    spec.values["rings"] = 32.0f;
                }
                PrimitiveMesh::Validate(spec);
                return Model::CreateFromModelData(PrimitiveMesh::BuildModelData(spec), PrimitiveMesh::ToPath(spec));
            };
            shapes[0] = make("Sphere");
            shapes[1] = make("Cube");

            // ---- カメラ・ライト・置き場所・マテリアル ----
            camera.fovY = 0.5f;
            camera.aspectRatio = 1.0f;
            camera.nearZ = 0.05f;
            camera.farZ = 50.0f;
            camera.translate = { 0.0f, 0.0f, -2.6f };
            camera.rotate = { 0.0f, 0.0f, 0.0f };
            camera.Initialize();
            light.Initialize();
            light.SetColor({ 1.0f, 1.0f, 1.0f, 1.0f });
            light.SetDirection(Vector3::Normalize(Vector3{ 0.5f, -0.7f, 0.6f }));
            light.SetIntensity(1.0f);
            transform.Initialize();
            material = dx->CreateBufferResource((sizeof(PBR::MaterialConstants) + 255) & ~size_t(255));
            material->SetName(L"MaterialGraphPreviewMaterial");
            material->Map(0, nullptr, reinterpret_cast<void**>(&materialData));
            *materialData = PBR::MaterialConstants{};
            materialData->receiveShadows = 0.0f;       // プレビューは影を受けない
            ok = shapes[0] && shapes[1];
        }

        // 描画中 (ImGui を組み立てている間) に呼ぶ。描き終わったら、描画先をバックバッファに戻す
        void Render(int shape, float yaw, float pitch, const MaterialGraphAsset* asset) {
            if (!ok) return;
            auto* dx = DirectXCommon::GetInstance();
            auto cmd = dx->GetCommandList();

            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = color.Get();
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
            cmd->ResourceBarrier(1, &barrier);

            cmd->OMSetRenderTargets(1, &rtv, false, &dsv);
            cmd->ClearRenderTargetView(rtv, kClear, 0, nullptr);
            cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
            D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<float>(kSize), static_cast<float>(kSize), 0.0f, 1.0f };
            D3D12_RECT scissor{ 0, 0, static_cast<LONG>(kSize), static_cast<LONG>(kSize) };
            cmd->RSSetViewports(1, &viewport);
            cmd->RSSetScissorRects(1, &scissor);
            ID3D12DescriptorHeap* heaps[] = { dx->GetSRVHeap() };
            cmd->SetDescriptorHeaps(1, heaps);
            cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            constexpr float kDegToRad = 3.14159265f / 180.0f;
            transform.SetRotateEuler(Vector3{ pitch * kDegToRad, yaw * kDegToRad, 0.0f });
            transform.TransferMatrix();
            camera.UpdateMatrix();
            camera.TransferMatrix();
            PBR::DrawParams params;
            params.material = material->GetGPUVirtualAddress();
            if (asset) asset->FillDrawParams(params);
            Model* model = shapes[(std::clamp)(shape, 0, 1)].get();
            model->DrawPBR(transform, camera, light, params);

            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            cmd->ResourceBarrier(1, &barrier);

            // バックバッファに戻す (ImGui はバックバッファに描く。RenderTexture::EndRender と同じ)
            const UINT backBufferIndex = dx->GetSwapChain()->GetCurrentBackBufferIndex();
            D3D12_CPU_DESCRIPTOR_HANDLE backBuffer = dx->GetRTVHandle(backBufferIndex);
            D3D12_CPU_DESCRIPTOR_HANDLE backDepth = dx->GetDSVHandle();
            cmd->OMSetRenderTargets(1, &backBuffer, false, &backDepth);
            D3D12_VIEWPORT full{ 0.0f, 0.0f, static_cast<float>(dx->GetBackBufferWidth()), static_cast<float>(dx->GetBackBufferHeight()), 0.0f, 1.0f };
            D3D12_RECT fullScissor{ 0, 0, static_cast<LONG>(dx->GetBackBufferWidth()), static_cast<LONG>(dx->GetBackBufferHeight()) };
            cmd->RSSetViewports(1, &full);
            cmd->RSSetScissorRects(1, &fullScissor);
        }
    };

    // ============================================================
    // 初期化
    // ============================================================
    MaterialGraphWindow::MaterialGraphWindow(MaterialGraph::Domain domain) : domain_(domain) {
        isOpen_ = false;    // メニューの「Window」から開く
    }

    // ============================================================
    // グラフのファイルを消す
    // ============================================================
    namespace {
        bool EndsWith(const std::string& text, const char* suffix) {
            const std::string s = suffix;
            return text.size() > s.size() && text.compare(text.size() - s.size(), s.size(), s) == 0;
        }
    } // namespace

    bool MaterialGraphWindow::IsGraphFile(const std::string& path) {
        const std::string generic = std::filesystem::path(path).lexically_normal().generic_string();
        return EndsWith(generic, MG::kFileExtension) || EndsWith(generic, MG::kPostFileExtension);
    }

    int MaterialGraphWindow::CountGraphUses(const std::string& path) {
        SceneEditor* editor = SceneEditor::GetInstance();
        if (!editor->HasScene()) return 0;
        const std::string generic = std::filesystem::path(path).lexically_normal().generic_string();
        int count = 0;
        for (const SceneObjectData& o : editor->GetData()->objects) {
            for (const ComponentData& cd : o.components) {
                if (cd.type != "Material" && cd.type != "PostEffect") continue;
                const auto it = cd.params.find("graph");
                if (it != cd.params.end() && it->is_string() && std::filesystem::path(it->get<std::string>()).lexically_normal().generic_string() == generic) ++count;
            }
        }
        return count;
    }

    bool MaterialGraphWindow::DeleteGraphFile(const std::string& path, std::string& error) {
        const std::string generic = std::filesystem::path(path).lexically_normal().generic_string();
        if (!IsGraphFile(generic)) { error = "グラフのファイルではありません : " + generic; return false; }
        // ごみ箱へ (失敗したら何も変えない)
        if (!FileLauncher::MoveToRecycleBin(generic, error)) return false;
        // 読み込んでいたグラフを手放す (GPU が使い終わるまで少し待ってから消える)
        if (EndsWith(generic, MG::kPostFileExtension)) PostEffectLibrary::Get().Remove(generic);
        else MaterialGraphLibrary::Get().Remove(generic);
        // 今のシーンで使っていれば外す (ほかのシーンは、開いたときにグラフが無いので掛からない)
        SceneEditor* editor = SceneEditor::GetInstance();
        if (editor->HasScene()) {
            SceneData* data = editor->GetData();
            for (SceneObjectData& o : data->objects) {
                for (ComponentData& cd : o.components) {
                    if (cd.type != "Material" && cd.type != "PostEffect") continue;
                    const auto it = cd.params.find("graph");
                    if (it == cd.params.end() || !it->is_string()) continue;
                    if (std::filesystem::path(it->get<std::string>()).lexically_normal().generic_string() != generic) continue;
                    cd.params["graph"] = std::string();
                    data->dirty = true;
                }
            }
        }
        return true;
    }

    bool MaterialGraphWindow::DrawDeleteGraphPopup(const char* popupId, const std::string& path, std::string& error) {
        bool deleted = false;
        if (!ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return false;
        ImGui::Text("%s", path.c_str());
        ImGui::Text("このグラフのファイルを、Windows のごみ箱へ移します (ごみ箱から戻せます)。");
        const int uses = CountGraphUses(path);
        if (uses > 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "今のシーンの %d 個の Material / PostEffect で使っています。それらの graph は空になります。", uses);
        }
        ImGui::TextDisabled("ほかのシーンで使っている物は、そのシーンを開いたときにグラフが無いので、掛からなくなります。");
        if (!error.empty()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "%s", error.c_str());
        ImGui::Separator();
        if (ImGui::Button("ごみ箱へ移す")) {
            error.clear();
            if (DeleteGraphFile(path, error)) {
                deleted = true;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("やめる")) {
            error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return deleted;
    }

    void MaterialGraphWindow::DropIfRemoved() {
        if (!asset_) return;
        // 消された (ライブラリから手放された) グラフは、もう Acquire で同じ物が返らない
        if (AcquireAsset(assetPath_) == asset_) return;
        asset_ = nullptr;
        assetPath_.clear();
        followedGraph_.clear();
        selectedNode_ = selectedLink_ = draggingNode_ = 0;
        selection_.clear();
        linking_ = false;
        saveTimer_ = -1.0f;
    }

    GraphAsset* MaterialGraphWindow::AcquireAsset(const std::string& path) const {
        if (IsPost()) return PostEffectLibrary::Get().Acquire(path);
        return MaterialGraphLibrary::Get().Acquire(path);
    }

    GraphAsset* MaterialGraphWindow::CreateAsset(const std::string& path) const {
        if (IsPost()) return PostEffectLibrary::Get().Create(path);
        return MaterialGraphLibrary::Get().Create(path);
    }

    std::vector<std::string> MaterialGraphWindow::ListAssetFiles() const {
        return IsPost() ? PostEffectLibrary::ListFiles() : MaterialGraphLibrary::ListFiles();
    }

    MaterialGraphWindow::~MaterialGraphWindow() = default;

    void MaterialGraphWindow::Finalize() {
        // 保存していない変更があれば書いておく
        if (asset_ && asset_->HasUnsavedChanges() && autoSave_) asset_->Save();
        asset_ = nullptr;           // グラフは MaterialGraphLibrary::Finalize が消す
        assetPath_.clear();
        preview_.reset();           // 描画先・奥行き・ヒープ・球と立方体のモデル・カメラ・ライトの定数バッファ
    }

    // ============================================================
    // 更新 (描画コマンドを積む前)
    // ============================================================
    void MaterialGraphWindow::Update() {
        DropIfRemoved();
        if (IsPost()) {
            FollowSelection();
            PostEffectLibrary::Get().Update();
            if (saveTimer_ >= 0.0f) {
                saveTimer_ -= ImGui::GetIO().DeltaTime;
                if (saveTimer_ < 0.0f && asset_ && asset_->HasUnsavedChanges()) asset_->Save();
            }
            return;
        }
        // プレビューの準備 (モデルの画像の読み込みがあるので、更新中に)
        if (!preview_) {
            preview_ = std::make_unique<Preview>();
            preview_->Create();
        }

        // プレビューを PBR で描くには、環境 (映り込み) と影の資源が要る。シーンに PBR の物が無いときは、ここで用意する
        SceneEditor* editor = SceneEditor::GetInstance();
        if (editor->HasScene()) {
            const SceneData* data = editor->GetData();
            if (!Environment::Get().IsReady()) Environment::Get().Update(data->environment, data->lighting);
            if (!ShadowMap::Get().IsReady()) ShadowMap::Get().Update(data->shadows);
        }

        FollowSelection();
        MaterialGraphLibrary::Get().Update();

        // すぐ保存 : いじり終わって少したったら書く
        if (saveTimer_ >= 0.0f) {
            saveTimer_ -= ImGui::GetIO().DeltaTime;
            if (saveTimer_ < 0.0f && asset_ && asset_->HasUnsavedChanges()) asset_->Save();
        }
    }

    // 選んでいるオブジェクトが変わったら、そのグラフを開く
    void MaterialGraphWindow::FollowSelection() {
        SceneEditor* editor = SceneEditor::GetInstance();
        const uint32_t selected = editor->HasScene() ? editor->GetSelected() : 0;
        const std::string graph = SelectedGraphPath();
        if (selected == followedObject_ && graph == followedGraph_) return;
        followedObject_ = selected;
        followedGraph_ = graph;
        if (!graph.empty() && graph != assetPath_) OpenAsset(graph);
    }

    std::string MaterialGraphWindow::SelectedGraphPath(bool* hasComponent) const {
        if (hasComponent) *hasComponent = false;
        SceneEditor* editor = SceneEditor::GetInstance();
        if (!editor->HasScene()) return std::string();
        const SceneObjectData* o = editor->GetData()->Find(editor->GetSelected());
        if (!o) return std::string();
        for (const ComponentData& cd : o->components) {
            if (cd.type != ComponentType()) continue;
            if (hasComponent) *hasComponent = true;
            if (cd.params.contains("graph") && cd.params["graph"].is_string()) return cd.params["graph"].get<std::string>();
            return std::string();
        }
        return std::string();
    }

    void MaterialGraphWindow::OpenAsset(const std::string& path) {
        // 前のグラフをいじっていて、まだ書いていなければ書く
        if (asset_ && asset_->HasUnsavedChanges() && autoSave_) asset_->Save();
        asset_ = AcquireAsset(path);
        assetPath_ = asset_ ? asset_->GetPath() : std::string();
        selectedNode_ = selectedLink_ = draggingNode_ = 0;
        selection_.clear();
        range_.Cancel();
        linking_ = false;
        centerRequested_ = true;
        saveTimer_ = -1.0f;
    }

    void MaterialGraphWindow::AssignToSelected(const std::string& path, bool objectScope) {
        SceneEditor* editor = SceneEditor::GetInstance();
        if (!editor->HasScene()) return;
        SceneData* data = editor->GetData();
        SceneObjectData* o = data->Find(editor->GetSelected());
        if (!o) return;
        bool found = false;
        for (ComponentData& cd : o->components) {
            if (cd.type != ComponentType()) continue;
            cd.params["graph"] = path;
            found = true;
            break;
        }
        if (!found && IsPost()) {
            // PostEffect が無ければ足す (初期値 + graph + 掛ける範囲)
            PostEffectSettings settings;
            settings.graph = path;
            settings.scope = objectScope ? "Object" : "Screen";
            JsonWriteVisitor writer;
            ReflectPostEffectSettings(writer, settings);
            ComponentData cd;
            cd.type = "PostEffect";
            cd.params = writer.Result();
            o->components.push_back(cd);
        } else if (!found) {
            // Material が無ければ足す (初期値 + graph)
            MaterialSettings settings;
            settings.graph = path;
            JsonWriteVisitor writer;
            ReflectMaterialSettings(writer, settings);
            ComponentData cd;
            cd.type = "Material";
            cd.params = writer.Result();
            o->components.push_back(cd);
        }
        data->dirty = true;
        followedGraph_ = path;
        OpenAsset(path);
    }

    std::string MaterialGraphWindow::NewGraphPath(const std::string& baseName) const {
        const std::string base = std::string(MG::Folder(domain_)) + "/" + SafeName(baseName);
        const std::string extension = MG::FileExtension(domain_);
        std::error_code ec;
        std::string path = base + extension;
        for (int i = 1; std::filesystem::exists(path, ec); ++i) {
            char suffix[16];
            std::snprintf(suffix, sizeof(suffix), "_%03d", i);
            path = base + suffix + extension;
        }
        return path;
    }

    void MaterialGraphWindow::Edited() {
        if (!asset_) return;
        asset_->MarkEdited();
        if (autoSave_) saveTimer_ = 0.6f;
    }

    // ============================================================
    // Draw
    // ============================================================
    void MaterialGraphWindow::Draw() {
        ImGui::SetNextWindowSize(ImVec2(1100.0f, 640.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
        DropIfRemoved();

        ImGuiIO& io = ImGui::GetIO();
        if (asset_ && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
            asset_->Save();
        }
        // 開いているグラフが変わったら、元に戻すの履歴を消す
        if (assetPath_ != historyPath_) {
            history_.Reset();
            historyPath_ = assetPath_;
        }
        HandleShortcuts();

        ImGui::BeginChild("##mgSide", ImVec2(kSidePanelW, 0.0f), ImGuiChildFlags_Borders);
        DrawSidePanel();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##mgCanvas", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        DrawCanvas();
        ImGui::EndChild();
        TrackHistory();
        ImGui::End();
    }

    // ============================================================
    // 左のパネル
    // ============================================================
    void MaterialGraphWindow::DrawSidePanel() {
        if (IsPost()) DrawPostPreview();
        else DrawPreview();
        ImGui::Spacing();
        DrawAssetSection();
        ImGui::Spacing();
        DrawNodeInspector();
    }

    void MaterialGraphWindow::DrawPreview() {
        if (!preview_ || !preview_->ok) {
            ImGui::TextDisabled("プレビューを準備しています…");
            return;
        }
        if (previewSpin_) previewYaw_ = std::fmod(previewYaw_ + ImGui::GetIO().DeltaTime * 25.0f, 360.0f);
        preview_->Render(previewShape_, previewYaw_, previewPitch_, static_cast<const MaterialGraphAsset*>(asset_));

        const float x = (ImGui::GetContentRegionAvail().x - kPreviewSize) * 0.5f;
        if (x > 0.0f) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + x);
        ImGui::Image(static_cast<ImTextureID>(preview_->srv.ptr), ImVec2(kPreviewSize, kPreviewSize));
        if (ImGui::IsItemHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            previewYaw_ -= delta.x * 0.6f;
            previewPitch_ = (std::clamp)(previewPitch_ - delta.y * 0.6f, -85.0f, 85.0f);
            previewSpin_ = false;
        }
        const char* shapes[] = { "球", "立方体" };
        ImGui::SetNextItemWidth(90.0f);
        ImGui::Combo("##shape", &previewShape_, shapes, IM_ARRAYSIZE(shapes));
        ImGui::SameLine();
        ImGui::Checkbox("回す", &previewSpin_);
        if (!Environment::Get().IsReady() || !ShadowMap::Get().IsReady()) {
            ImGui::TextDisabled("環境 (映り込み) を準備しています…");
        }
    }

    // ポストエフェクト : 今の画面 (エフェクトを掛ける前) に、このグラフを画面全体として掛けた物
    void MaterialGraphWindow::DrawPostPreview() {
        auto* asset = static_cast<PostEffectAsset*>(asset_);
        uint32_t sourceW = 16, sourceH = 9;
        ScreenEffects::Get().GetSourceSize(sourceW, sourceH);
        const float width = (std::max)(ImGui::GetContentRegionAvail().x, 64.0f);
        const float height = width * static_cast<float>((std::max)(sourceH, 1u)) / static_cast<float>((std::max)(sourceW, 1u));
        if (!asset) {
            ImGui::TextDisabled("グラフを開くと、ここに今の画面に掛けた物が出ます");
            return;
        }
        if (!asset->IsReady()) {
            ImGui::TextDisabled("シェーダーを作っています…");
            return;
        }
        // 選んでいるオブジェクトの PostEffect に、このグラフが付いていれば、その強さ・パラメータで
        float intensity = 1.0f;
        float params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        SceneEditor* editor = SceneEditor::GetInstance();
        if (const SceneObjectData* o = editor->HasScene() ? editor->GetData()->Find(editor->GetSelected()) : nullptr) {
            for (const ComponentData& cd : o->components) {
                if (cd.type != "PostEffect") continue;
                const PostEffectSettings s = ReadPostEffectSettings(cd.params);
                if (std::filesystem::path(s.graph).generic_string() != assetPath_) continue;
                intensity = s.intensity;
                params[0] = s.paramA; params[1] = s.paramB; params[2] = s.paramC; params[3] = s.paramD;
                break;
            }
        }
        const uint32_t w = static_cast<uint32_t>(width), h = (std::max)(static_cast<uint32_t>(height), 1u);
        const D3D12_GPU_DESCRIPTOR_HANDLE image = ScreenEffects::Get().RenderPreview(asset, intensity, params, w, h);
        if (image.ptr == 0) {
            ImGui::TextDisabled("プレビューを出せません");
            return;
        }
        ImGui::Image(static_cast<ImTextureID>(image.ptr), ImVec2(static_cast<float>(w), static_cast<float>(h)));
        ImGui::TextDisabled("画面全体に掛けたときの見た目 (マスクは 1)");
    }

    void MaterialGraphWindow::DrawAssetSection() {
        ImGui::SeparatorText("グラフ");
        SceneEditor* editor = SceneEditor::GetInstance();
        const SceneObjectData* selected = editor->HasScene() ? editor->GetData()->Find(editor->GetSelected()) : nullptr;
        bool hasComponent = false;
        const std::string selectedGraph = SelectedGraphPath(&hasComponent);

        // ---- 選んでいるオブジェクト ----
        if (selected) {
            ImGui::Text("選んでいる物 : %s", selected->name.c_str());
            if (!IsPost() && selected->modelPath.empty()) ImGui::TextDisabled("(モデルが無いので、マテリアルは見えません)");
            if (selectedGraph.empty()) {
                if (IsPost()) {
                    ImGui::TextDisabled(hasComponent ? "PostEffect にグラフがありません" : "PostEffect が付いていません");
                    // 画面全体 (Screen) / このオブジェクトだけ (Object)
                    if (ImGui::Button("新しいグラフ : 画面全体に付ける", ImVec2(-FLT_MIN, 0.0f))) {
                        const std::string path = NewGraphPath(selected->name);
                        if (CreateAsset(path)) AssignToSelected(path, false);
                    }
                    if (ImGui::Button("新しいグラフ : この物だけに付ける", ImVec2(-FLT_MIN, 0.0f))) {
                        const std::string path = NewGraphPath(selected->name);
                        if (CreateAsset(path)) AssignToSelected(path, true);
                    }
                } else {
                    ImGui::TextDisabled(hasComponent ? "Material にグラフがありません" : "Material が付いていません");
                    if (ImGui::Button("新しいグラフを作って付ける", ImVec2(-FLT_MIN, 0.0f))) {
                        const std::string path = NewGraphPath(selected->name);
                        if (CreateAsset(path)) AssignToSelected(path);
                    }
                }
                if (ImGui::BeginCombo("##assignExisting", "今あるグラフを付ける…")) {
                    if (ImGui::IsWindowAppearing()) files_ = ListAssetFiles();
                    for (const std::string& file : files_) {
                        if (ImGui::Selectable(file.c_str())) AssignToSelected(file);
                    }
                    if (files_.empty()) ImGui::TextDisabled("(まだありません)");
                    ImGui::EndCombo();
                }
            } else if (selectedGraph != assetPath_) {
                ImGui::TextDisabled("この物のグラフ : %s", selectedGraph.c_str());
                if (ImGui::Button("この物のグラフを開く")) OpenAsset(selectedGraph);
                if (asset_) {
                    ImGui::SameLine();
                    if (ImGui::Button("今のグラフに替える")) AssignToSelected(assetPath_);
                }
            }
        } else {
            ImGui::TextDisabled("オブジェクトを選ぶと、そのグラフを開きます");
        }

        // ---- 開いているグラフ ----
        ImGui::Spacing();
        const std::string label = asset_ ? std::filesystem::path(assetPath_).filename().string() + (asset_->HasUnsavedChanges() ? " *" : "") : std::string("(開いていません)");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##openGraph", label.c_str())) {
            if (ImGui::IsWindowAppearing()) files_ = ListAssetFiles();
            for (const std::string& file : files_) {
                if (ImGui::Selectable(file.c_str(), file == assetPath_)) OpenAsset(file);
                // 右クリック : 開かずに消す
                if (ImGui::BeginPopupContextItem()) {
                    if (ImGui::MenuItem("このグラフを消す…")) {
                        deletePath_ = file;
                        deleteError_.clear();
                        deleteRequested_ = true;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndPopup();
                }
            }
            if (files_.empty()) ImGui::TextDisabled("(%s にグラフがありません)", MG::Folder(domain_));
            else ImGui::TextDisabled("右クリック : 消す");
            ImGui::EndCombo();
        }
        if (deleteRequested_) {
            deleteRequested_ = false;
            ImGui::OpenPopup("グラフを消す###mgDeleteGraph");
        }
        if (DrawDeleteGraphPopup("グラフを消す###mgDeleteGraph", deletePath_, deleteError_)) {
            files_ = ListAssetFiles();
            DropIfRemoved();
            if (!asset_) return;
        }

        // ボタンを並べる (幅が足りなければ次の行へ)
        bool firstInRow = true;
        auto place = [&firstInRow](const char* label, bool checkbox = false) {
            const ImGuiStyle& style = ImGui::GetStyle();
            float width = ImGui::CalcTextSize(label, nullptr, true).x + style.FramePadding.x * 2.0f;
            if (checkbox) width += ImGui::GetFrameHeight() + style.ItemInnerSpacing.x - style.FramePadding.x * 2.0f;
            if (!firstInRow) {
                ImGui::SameLine();
                if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
            }
            firstInRow = false;
        };
        if (IsPost()) {
            // どのオブジェクトにも付けずに、新しいグラフだけ作る
            place("新しいグラフを作る");
            if (ImGui::Button("新しいグラフを作る")) {
                const std::string path = NewGraphPath("PostEffect");
                if (CreateAsset(path)) OpenAsset(path);
            }
        }
        if (!asset_) return;
        place("保存 (Ctrl+S)");
        if (ImGui::Button("保存 (Ctrl+S)")) asset_->Save();
        place("読み直す");
        if (ImGui::Button("読み直す")) {
            asset_->Reload();
            ClearSelection();
        }
        place("すぐ保存", true);
        ImGui::Checkbox("すぐ保存", &autoSave_);
        ImGui::SetItemTooltip("いじった後、少したったら自動でファイルに書きます");
        place("消す…");
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.18f, 0.16f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.24f, 0.20f, 1.0f));
        if (ImGui::Button("消す…")) {
            deletePath_ = assetPath_;
            deleteError_.clear();
            deleteRequested_ = true;    // 次のフレームで確認を出す (上の確認と同じ所で開く)
        }
        ImGui::PopStyleColor(2);
        ImGui::SetItemTooltip("開いているグラフのファイルをごみ箱へ移します (使っている物からは外します)。\nほかのグラフは、上の一覧で右クリック");

        // ---- 状態 ----
        if (!asset_->GetError().empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.4f, 1.0f));
            ImGui::TextWrapped("%s", asset_->GetError().c_str());
            ImGui::PopStyleColor();
        } else if (asset_->IsCompiling() || !asset_->IsUpToDate()) {
            ImGui::TextDisabled("シェーダーを作っています…");
        } else {
            ImGui::TextDisabled("OK");
        }
    }

    bool MaterialGraphWindow::DrawInputValue(MG::Node& node, int input) {
        const MG::NodeDef& def = MG::GetDef(node.kind);
        const MG::PinDef& pin = def.inputs[input];
        auto& v = node.inputs[input];
        ImGui::PushID(input);
        bool changed = false;
        if (pin.flags & MG::kPinColor) {
            changed = ImGui::ColorEdit3(pin.name, v.data(), ImGuiColorEditFlags_Float);
        } else {
            switch (pin.dim) {
            case 2: changed = ImGui::DragFloat2(pin.name, v.data(), 0.01f); break;
            case 3: changed = ImGui::DragFloat3(pin.name, v.data(), 0.01f); break;
            case 4: changed = ImGui::DragFloat4(pin.name, v.data(), 0.01f); break;
            default: changed = ImGui::DragFloat(pin.name, &v[0], 0.01f); break;
            }
        }
        ImGui::PopID();
        return changed;
    }

    bool MaterialGraphWindow::DrawTextureField(MG::Node& node) {
        bool changed = false;
        const std::string preview = node.texture.empty() ? std::string("(なし = 白)") : std::filesystem::path(node.texture).filename().string();
        if (ImGui::BeginCombo("画像", preview.c_str())) {
            if (ImGui::IsWindowAppearing()) images_ = ScanImages();
            if (ImGui::Selectable("(なし = 白)", node.texture.empty())) { node.texture.clear(); changed = true; }
            for (const std::string& file : images_) {
                if (ImGui::Selectable(file.c_str(), file == node.texture)) { node.texture = file; changed = true; }
            }
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            for (const char* type : { ImGuiPropertyVisitor::kTexturePayload, ImGuiPropertyVisitor::kAssetPayload }) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(type)) {
                    node.texture = std::string(static_cast<const char*>(payload->Data));
                    changed = true;
                }
            }
            ImGui::EndDragDropTarget();
        }
        const auto& modes = MG::TextureModeNames();
        if (ImGui::BeginCombo("読み方", modes[(std::clamp)(node.textureMode, 0, 3)].c_str())) {
            for (int i = 0; i < static_cast<int>(modes.size()); ++i) {
                if (ImGui::Selectable(modes[i].c_str(), i == node.textureMode)) { node.textureMode = i; changed = true; }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    void MaterialGraphWindow::DrawNodeInspector() {
        if (!asset_) return;
        MG::Graph& graph = asset_->GetGraph();
        if (selection_.size() > 1) {
            ImGui::SeparatorText("いくつか選んでいます");
            ImGui::TextDisabled("%d 個のノード (値は 1 つだけ選んだときに出ます)", static_cast<int>(selection_.size()));
            ImGui::TextDisabled("ドラッグでまとめて動かす / Delete で消す / Ctrl+C でコピー");
            return;
        }
        MG::Node* node = selectedNode_ ? graph.Find(selectedNode_) : nullptr;
        if (!node) {
            // 何も選んでいないとき : 出力ノード (マテリアルなら、ノード無しで色・金属・粗さ・発光をいじれる)
            for (MG::Node& n : graph.nodes) if (IsOutputKind(n.kind)) { node = &n; break; }
        }
        if (!node) return;
        const MG::NodeDef& def = MG::GetDef(node->kind);
        ImGui::SeparatorText(def.label);
        if (def.help && *def.help) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", def.help);
            ImGui::PopStyleColor();
        }
        ImGui::PushID(static_cast<int>(node->id));
        ImGui::PushItemWidth(-90.0f);
        bool changed = false;
        if (node->kind == MG::Kind::Float) changed |= ImGui::DragFloat("値", &node->value[0], 0.01f);
        if (node->kind == MG::Kind::Color) changed |= ImGui::ColorEdit4("色", node->value.data(), ImGuiColorEditFlags_Float);
        if (node->kind == MG::Kind::Texture) changed |= DrawTextureField(*node);
        for (int i = 0; i < static_cast<int>(def.inputs.size()); ++i) {
            const MG::PinDef& pin = def.inputs[i];
            if (graph.LinkInto(node->id, i)) {
                ImGui::TextDisabled("%s : つながっています", pin.name);
                continue;
            }
            if (pin.flags & MG::kPinDefaultUV) { ImGui::TextDisabled(IsPost() ? "%s : 画面の UV" : "%s : モデルの UV", pin.name); continue; }
            if (pin.flags & MG::kPinDefaultScreen) { ImGui::TextDisabled("%s : (その場所の画面の色)", pin.name); continue; }
            if (pin.flags & MG::kPinDefaultMask) { ImGui::TextDisabled("%s : (マスク。Screen なら 1)", pin.name); continue; }
            if (pin.flags & MG::kPinOnlyConnected) { ImGui::TextDisabled("%s : (つないだときだけ使う)", pin.name); continue; }
            changed |= DrawInputValue(*node, i);
        }
        ImGui::PopItemWidth();
        ImGui::PopID();
        if (changed) Edited();
    }

    // ============================================================
    // キャンバスの座標
    // ============================================================
    ImVec2 MaterialGraphWindow::ToScreen(const ImVec2& p) const {
        return ImVec2(canvasMin_.x + (p.x + pan_.x) * zoom_, canvasMin_.y + (p.y + pan_.y) * zoom_);
    }

    ImVec2 MaterialGraphWindow::ToCanvas(const ImVec2& s) const {
        return ImVec2((s.x - canvasMin_.x) / zoom_ - pan_.x, (s.y - canvasMin_.y) / zoom_ - pan_.y);
    }

    float MaterialGraphWindow::NodeHeight(const MG::Node& node) const {
        const MG::NodeDef& def = MG::GetDef(node.kind);
        const size_t rows = (std::max)(def.inputs.size(), def.outputs.size());
        float h = kHeaderH + kRowH * static_cast<float>(rows) + 8.0f;
        if (node.kind == MG::Kind::Texture || node.kind == MG::Kind::Float || node.kind == MG::Kind::Color) h += kRowH;
        return h;
    }

    void MaterialGraphWindow::NodeRect(const MG::Node& node, ImVec2& mn, ImVec2& mx) const {
        mn = ToScreen(ImVec2(node.x, node.y));
        mx = ToScreen(ImVec2(node.x + kNodeW, node.y + NodeHeight(node)));
    }

    ImVec2 MaterialGraphWindow::InputPin(const MG::Node& node, int pin) const {
        return ToScreen(ImVec2(node.x, node.y + kHeaderH + kRowH * (static_cast<float>(pin) + 0.5f)));
    }

    ImVec2 MaterialGraphWindow::OutputPin(const MG::Node& node, int pin) const {
        return ToScreen(ImVec2(node.x + kNodeW, node.y + kHeaderH + kRowH * (static_cast<float>(pin) + 0.5f)));
    }

    // 入力の丸か、その行の左半分
    bool MaterialGraphWindow::HitInputPin(const ImVec2& mouse, uint32_t& outNode, int& outPin) const {
        if (!asset_) return false;
        const MG::Graph& graph = asset_->GetGraph();
        for (auto it = graph.nodes.rbegin(); it != graph.nodes.rend(); ++it) {
            const MG::NodeDef& def = MG::GetDef(it->kind);
            for (int i = 0; i < static_cast<int>(def.inputs.size()); ++i) {
                const ImVec2 p = InputPin(*it, i);
                const bool onPin = Distance(mouse, p) <= kPinR * zoom_ * 2.0f;
                const bool onRow = mouse.x >= p.x && mouse.x <= p.x + kNodeW * 0.5f * zoom_ && std::fabs(mouse.y - p.y) <= kRowH * 0.5f * zoom_;
                if (onPin || onRow) { outNode = it->id; outPin = i; return true; }
            }
        }
        return false;
    }

    // 出力の丸か、その行の右半分
    bool MaterialGraphWindow::HitOutputPin(const ImVec2& mouse, uint32_t& outNode, int& outPin) const {
        if (!asset_) return false;
        const MG::Graph& graph = asset_->GetGraph();
        for (auto it = graph.nodes.rbegin(); it != graph.nodes.rend(); ++it) {
            const MG::NodeDef& def = MG::GetDef(it->kind);
            for (int i = 0; i < static_cast<int>(def.outputs.size()); ++i) {
                const ImVec2 p = OutputPin(*it, i);
                const bool onPin = Distance(mouse, p) <= kPinR * zoom_ * 2.0f;
                const bool onRow = mouse.x <= p.x && mouse.x >= p.x - kNodeW * 0.5f * zoom_ && std::fabs(mouse.y - p.y) <= kRowH * 0.5f * zoom_;
                if (onPin || onRow) { outNode = it->id; outPin = i; return true; }
            }
        }
        return false;
    }

    uint32_t MaterialGraphWindow::HitNode(const ImVec2& mouse) const {
        if (!asset_) return 0;
        const MG::Graph& graph = asset_->GetGraph();
        for (auto it = graph.nodes.rbegin(); it != graph.nodes.rend(); ++it) {
            ImVec2 mn, mx;
            NodeRect(*it, mn, mx);
            if (mouse.x >= mn.x && mouse.x <= mx.x && mouse.y >= mn.y && mouse.y <= mx.y) return it->id;
        }
        return 0;
    }

    uint32_t MaterialGraphWindow::HitLink(const ImVec2& mouse) const {
        if (!asset_) return 0;
        const MG::Graph& graph = asset_->GetGraph();
        for (const MG::Link& l : graph.links) {
            const MG::Node* from = graph.Find(l.fromNode);
            const MG::Node* to = graph.Find(l.toNode);
            if (!from || !to) continue;
            const ImVec2 a = OutputPin(*from, l.fromPin), d = InputPin(*to, l.toPin);
            const float k = (std::max)(40.0f * zoom_, std::fabs(d.x - a.x) * 0.5f);
            const ImVec2 b(a.x + k, a.y), c(d.x - k, d.y);
            ImVec2 prev = a;
            for (int i = 1; i <= 24; ++i) {
                const ImVec2 p = Bezier(a, b, c, d, static_cast<float>(i) / 24.0f);
                if (DistToSegment(mouse, prev, p) <= 5.0f) return l.id;
                prev = p;
            }
        }
        return 0;
    }

    void MaterialGraphWindow::DeleteSelection() {
        if (!asset_) return;
        MG::Graph& graph = asset_->GetGraph();
        if (selectedLink_ != 0) {
            graph.RemoveLink(selectedLink_);
            selectedLink_ = 0;
            Edited();
        } else if (!selection_.empty()) {
            bool removed = false;
            for (uint32_t id : selection_) {
                const MG::Node* node = graph.Find(id);
                if (node && !IsOutputKind(node->kind)) { graph.RemoveNode(id); removed = true; }
            }
            ClearSelection();
            if (removed) Edited();
        }
    }

    // ============================================================
    // いくつも選ぶ・元に戻す / やり直す・コピー / 貼り付け
    // ============================================================
    namespace {
        // コピーしたノード (グラフの種類ごと。別のグラフにも貼れる)
        struct GraphClipboard {
            std::vector<MG::Node> nodes;
            std::vector<MG::Link> links;    // コピーしたノード同士の線
        };
        GraphClipboard& Clipboard(MG::Domain domain) {
            static GraphClipboard clipboards[2];
            return clipboards[domain == MG::Domain::PostEffect ? 1 : 0];
        }
        std::string GraphKey(const MG::Graph& graph) { return graph.ToJson().dump(); }
    }

    bool MaterialGraphWindow::IsSelected(uint32_t id) const {
        return std::find(selection_.begin(), selection_.end(), id) != selection_.end();
    }

    void MaterialGraphWindow::SelectOnly(uint32_t id) {
        selection_.assign(1, id);
        selectedNode_ = id;
        selectedLink_ = 0;
    }

    void MaterialGraphWindow::ClearSelection() {
        selection_.clear();
        selectedNode_ = selectedLink_ = 0;
    }

    void MaterialGraphWindow::SelectInRect(const ImVec2& mn, const ImVec2& mx, bool add) {
        if (!asset_) return;
        if (!add) selection_.clear();
        selectedLink_ = 0;
        for (const MG::Node& n : asset_->GetGraph().nodes) {
            ImVec2 a, b;
            NodeRect(n, a, b);
            if (CanvasRangeSelect::Overlaps(mn, mx, ToCanvas(a), ToCanvas(b)) && !IsSelected(n.id)) selection_.push_back(n.id);
        }
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
    }

    void MaterialGraphWindow::SelectAll() {
        if (!asset_) return;
        selection_.clear();
        for (const MG::Node& n : asset_->GetGraph().nodes) selection_.push_back(n.id);
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = 0;
    }

    void MaterialGraphWindow::HandleShortcuts() {
        if (!asset_) return;
        ImGuiIO& io = ImGui::GetIO();
        if (!io.KeyCtrl || io.WantTextInput || !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return;
        if (linking_ || draggingNode_ != 0) return;
        if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) { if (io.KeyShift) Redo(); else Undo(); }
        else if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) Redo();
        else if (ImGui::IsKeyPressed(ImGuiKey_C, false)) CopySelection();
        else if (ImGui::IsKeyPressed(ImGuiKey_V, false)) PasteClipboard();
        else if (ImGui::IsKeyPressed(ImGuiKey_A, false)) SelectAll();
    }

    void MaterialGraphWindow::TrackHistory() {
        if (!asset_) return;
        const bool busy = linking_ || draggingNode_ != 0 || range_.IsDragging() || EditHistoryInput::PointerBusy();
        history_.Track(asset_->GetGraph(), GraphKey, busy);
    }

    void MaterialGraphWindow::Undo() {
        if (!asset_ || !history_.Undo(asset_->GetGraph(), GraphKey)) return;
        selection_.erase(std::remove_if(selection_.begin(), selection_.end(),
            [this](uint32_t id) { return asset_->GetGraph().Find(id) == nullptr; }), selection_.end());
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = 0;
        Edited();
    }

    void MaterialGraphWindow::Redo() {
        if (!asset_ || !history_.Redo(asset_->GetGraph(), GraphKey)) return;
        selection_.erase(std::remove_if(selection_.begin(), selection_.end(),
            [this](uint32_t id) { return asset_->GetGraph().Find(id) == nullptr; }), selection_.end());
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = 0;
        Edited();
    }

    void MaterialGraphWindow::CopySelection() {
        if (!asset_) return;
        const MG::Graph& graph = asset_->GetGraph();
        GraphClipboard copied;
        for (uint32_t id : selection_) {
            const MG::Node* n = graph.Find(id);
            if (n && !IsOutputKind(n->kind)) copied.nodes.push_back(*n);    // 出力ノードは 1 つだけなので写さない
        }
        if (copied.nodes.empty()) return;
        auto inCopy = [&copied](uint32_t id) {
            for (const MG::Node& n : copied.nodes) if (n.id == id) return true;
            return false;
        };
        for (const MG::Link& l : graph.links) {
            if (inCopy(l.fromNode) && inCopy(l.toNode)) copied.links.push_back(l);
        }
        Clipboard(domain_) = std::move(copied);
    }

    void MaterialGraphWindow::PasteClipboard() {
        if (!asset_) return;
        const GraphClipboard& clip = Clipboard(domain_);
        if (clip.nodes.empty()) return;
        MG::Graph& graph = asset_->GetGraph();
        // 貼る場所 : マウスがキャンバスの上なら、そこにまとまりの左上を。外なら元の所から少しずらす
        float minX = FLT_MAX, minY = FLT_MAX;
        for (const MG::Node& n : clip.nodes) { minX = (std::min)(minX, n.x); minY = (std::min)(minY, n.y); }
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        float dx = 30.0f, dy = 30.0f;
        if (mouse.x >= canvasMin_.x && mouse.y >= canvasMin_.y && mouse.x < canvasMax_.x && mouse.y < canvasMax_.y) {
            const ImVec2 c = ToCanvas(mouse);
            dx = c.x - minX;
            dy = c.y - minY;
        }
        std::map<uint32_t, uint32_t> newIds;
        selection_.clear();
        for (const MG::Node& n : clip.nodes) {
            if (!MG::InDomain(n.kind, domain_)) continue;
            const uint32_t id = graph.AddNode(n.kind, n.x + dx, n.y + dy);
            if (MG::Node* added = graph.Find(id)) {
                added->inputs = n.inputs;
                added->value = n.value;
                added->texture = n.texture;
                added->textureMode = n.textureMode;
            }
            newIds[n.id] = id;
            selection_.push_back(id);
        }
        for (const MG::Link& l : clip.links) {
            const auto from = newIds.find(l.fromNode), to = newIds.find(l.toNode);
            if (from != newIds.end() && to != newIds.end()) graph.Connect(from->second, l.fromPin, to->second, l.toPin);
        }
        selectedNode_ = selection_.size() == 1 ? selection_.front() : 0;
        selectedLink_ = 0;
        Edited();
    }

    // つないでいない入力の値 (ノードの上に出す)
    std::string MaterialGraphWindow::InputValueText(const MG::Node& node, int input) const {
        const MG::NodeDef& def = MG::GetDef(node.kind);
        const MG::PinDef& pin = def.inputs[input];
        if (pin.flags & MG::kPinDefaultUV) return "(UV)";
        if (pin.flags & MG::kPinDefaultScreen) return "(画面)";
        if (pin.flags & MG::kPinDefaultMask) return "(マスク)";
        if (pin.flags & MG::kPinOnlyConnected) return "";
        if (pin.flags & MG::kPinColor) return "";      // 色は四角で出す
        const auto& v = node.inputs[input];
        char text[64];
        switch (pin.dim) {
        case 2: std::snprintf(text, sizeof(text), "%.2g, %.2g", v[0], v[1]); break;
        case 3: std::snprintf(text, sizeof(text), "%.2g, %.2g, %.2g", v[0], v[1], v[2]); break;
        case 4: std::snprintf(text, sizeof(text), "%.2g, %.2g, %.2g, %.2g", v[0], v[1], v[2], v[3]); break;
        default: std::snprintf(text, sizeof(text), "%.3g", v[0]); break;
        }
        return text;
    }

    // ============================================================
    // ノード・線
    // ============================================================
    void MaterialGraphWindow::DrawLink(ImDrawList* dl, const MG::Link& l) {
        const MG::Graph& graph = asset_->GetGraph();
        const MG::Node* from = graph.Find(l.fromNode);
        const MG::Node* to = graph.Find(l.toNode);
        if (!from || !to) return;
        const ImVec2 a = OutputPin(*from, l.fromPin), d = InputPin(*to, l.toPin);
        const float k = (std::max)(40.0f * zoom_, std::fabs(d.x - a.x) * 0.5f);
        const bool selected = l.id == selectedLink_;
        const ImU32 col = selected ? IM_COL32(255, 200, 60, 255) : PinColor(OutputDim(*from, l.fromPin));
        dl->AddBezierCubic(a, ImVec2(a.x + k, a.y), ImVec2(d.x - k, d.y), d, col, (selected ? 3.5f : 2.2f) * zoom_);
    }

    void MaterialGraphWindow::DrawNode(ImDrawList* dl, const MG::Node& node) {
        const MG::NodeDef& def = MG::GetDef(node.kind);
        const MG::Graph& graph = asset_->GetGraph();
        ImVec2 mn, mx;
        NodeRect(node, mn, mx);
        const float rounding = 6.0f * zoom_;
        const bool selected = IsSelected(node.id) || node.id == selectedNode_;

        dl->AddRectFilled(mn, mx, IM_COL32(36, 36, 44, 245), rounding);
        dl->AddRectFilled(mn, ImVec2(mx.x, mn.y + kHeaderH * zoom_), HeaderColor(def), rounding, ImDrawFlags_RoundCornersTop);
        dl->AddRect(mn, mx, selected ? IM_COL32(255, 200, 60, 255) : IM_COL32(90, 90, 105, 255), rounding, 0, selected ? 2.5f : 1.0f);

        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize() * zoom_;
        const float small = fs * 0.88f;
        dl->PushClipRect(mn, mx, true);
        dl->AddText(font, fs, ImVec2(mn.x + 8.0f * zoom_, mn.y + 4.0f * zoom_), IM_COL32(255, 255, 255, 255), def.label);

        // 入力 (左)
        for (int i = 0; i < static_cast<int>(def.inputs.size()); ++i) {
            const MG::PinDef& pin = def.inputs[i];
            const ImVec2 p = InputPin(node, i);
            const bool linked = graph.LinkInto(node.id, i) != nullptr;
            float x = p.x + 10.0f * zoom_;
            const float y = p.y - small * 0.5f;
            dl->AddText(font, small, ImVec2(x, y), linked ? IM_COL32(235, 235, 245, 255) : IM_COL32(175, 175, 190, 255), pin.name);
            if (linked) continue;
            x += font->CalcTextSizeA(small, FLT_MAX, 0.0f, pin.name).x + 6.0f * zoom_;
            if ((pin.flags & MG::kPinColor) && !(pin.flags & MG::kPinDefaultScreen)) {
                const auto& v = node.inputs[i];
                const ImU32 swatch = IM_COL32(static_cast<int>((std::clamp)(v[0], 0.0f, 1.0f) * 255.0f), static_cast<int>((std::clamp)(v[1], 0.0f, 1.0f) * 255.0f),
                    static_cast<int>((std::clamp)(v[2], 0.0f, 1.0f) * 255.0f), 255);
                dl->AddRectFilled(ImVec2(x, p.y - 5.0f * zoom_), ImVec2(x + 16.0f * zoom_, p.y + 5.0f * zoom_), swatch, 2.0f * zoom_);
            } else {
                const std::string value = InputValueText(node, i);
                if (!value.empty()) dl->AddText(font, small, ImVec2(x, y), IM_COL32(130, 170, 220, 255), value.c_str());
            }
        }
        // 出力 (右)
        for (int i = 0; i < static_cast<int>(def.outputs.size()); ++i) {
            const ImVec2 p = OutputPin(node, i);
            const char* name = def.outputs[i].name;
            const float w = font->CalcTextSizeA(small, FLT_MAX, 0.0f, name).x;
            dl->AddText(font, small, ImVec2(p.x - 10.0f * zoom_ - w, p.y - small * 0.5f), IM_COL32(235, 235, 245, 255), name);
        }
        // 下の行 : 値 / 色 / 画像の名前
        const size_t rows = (std::max)(def.inputs.size(), def.outputs.size());
        const ImVec2 extra = ToScreen(ImVec2(node.x + 10.0f, node.y + kHeaderH + kRowH * static_cast<float>(rows) + 2.0f));
        if (node.kind == MG::Kind::Float) {
            char text[32];
            std::snprintf(text, sizeof(text), "%.3g", node.value[0]);
            dl->AddText(font, small, extra, IM_COL32(130, 170, 220, 255), text);
        } else if (node.kind == MG::Kind::Color) {
            const ImU32 swatch = IM_COL32(static_cast<int>((std::clamp)(node.value[0], 0.0f, 1.0f) * 255.0f), static_cast<int>((std::clamp)(node.value[1], 0.0f, 1.0f) * 255.0f),
                static_cast<int>((std::clamp)(node.value[2], 0.0f, 1.0f) * 255.0f), 255);
            dl->AddRectFilled(extra, ImVec2(extra.x + (kNodeW - 20.0f) * zoom_, extra.y + (kRowH - 6.0f) * zoom_), swatch, 3.0f * zoom_);
        } else if (node.kind == MG::Kind::Texture) {
            const std::string name = node.texture.empty() ? std::string("(画像なし)") : std::filesystem::path(node.texture).filename().string();
            dl->AddText(font, small, extra, IM_COL32(220, 200, 150, 255), name.c_str());
        }
        dl->PopClipRect();

        // 丸
        for (int i = 0; i < static_cast<int>(def.inputs.size()); ++i) {
            const bool linked = graph.LinkInto(node.id, i) != nullptr;
            const ImU32 col = PinColor(def.inputs[i].dim);
            if (linked) dl->AddCircleFilled(InputPin(node, i), kPinR * zoom_, col);
            else dl->AddCircle(InputPin(node, i), kPinR * zoom_, col, 0, 1.6f * zoom_);
        }
        for (int i = 0; i < static_cast<int>(def.outputs.size()); ++i) {
            dl->AddCircleFilled(OutputPin(node, i), kPinR * zoom_, PinColor(def.outputs[i].dim));
        }
    }

    // ============================================================
    // キャンバス
    // ============================================================
    void MaterialGraphWindow::DrawCanvas() {
        canvasMin_ = ImGui::GetCursorScreenPos();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        if (avail.x < 32.0f || avail.y < 32.0f) return;
        canvasMax_ = ImVec2(canvasMin_.x + avail.x, canvasMin_.y + avail.y);

        ImGui::InvisibleButton("##mgCanvasArea", avail,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        const bool hovered = ImGui::IsItemHovered();
        const bool engaged = hovered || ImGui::IsItemActive();
        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 mouse = io.MousePos;

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(canvasMin_, canvasMax_, true);
        dl->AddRectFilled(canvasMin_, canvasMax_, IM_COL32(24, 24, 29, 255));
        if (!asset_) {
            dl->AddText(ImVec2(canvasMin_.x + 16.0f, canvasMin_.y + 16.0f), IM_COL32(170, 170, 185, 255),
                IsPost() ? "オブジェクトを選んで、左の「新しいグラフ : 画面全体に付ける / この物だけに付ける」か、グラフを開いてください"
                         : "オブジェクトを選んで、左の「新しいグラフを作って付ける」か、グラフを開いてください");
            dl->PopClipRect();
            return;
        }
        MG::Graph& graph = asset_->GetGraph();

        // 開いたとき : ノードが見える所へ
        if (centerRequested_ && !graph.nodes.empty()) {
            centerRequested_ = false;
            float minX = FLT_MAX, minY = FLT_MAX;
            for (const MG::Node& n : graph.nodes) { minX = (std::min)(minX, n.x); minY = (std::min)(minY, n.y); }
            pan_ = ImVec2(-minX + 30.0f, -minY + 30.0f);
            zoom_ = 1.0f;
        }

        // ---- ズーム (マウスの所を中心に) ----
        if (hovered && io.MouseWheel != 0.0f) {
            const ImVec2 before = ToCanvas(mouse);
            zoom_ = (std::clamp)(zoom_ * (io.MouseWheel > 0.0f ? 1.1f : 1.0f / 1.1f), 0.35f, 2.0f);
            pan_.x = (mouse.x - canvasMin_.x) / zoom_ - before.x;
            pan_.y = (mouse.y - canvasMin_.y) / zoom_ - before.y;
        }

        // ---- パン (中ボタン / Alt + 左) ----
        const bool panGesture = ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)
            || (io.KeyAlt && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f));
        if (engaged && panGesture) {
            pan_.x += io.MouseDelta.x / zoom_;
            pan_.y += io.MouseDelta.y / zoom_;
        }

        // ---- 左クリック : 出力の丸 → つなぐ / 入力の丸 → つなぐ (つながっていれば外してつなぎ直す) / ノード → 選んで動かす / 線 → 選ぶ ----
        //   空いている所 : ドラッグで四角の範囲選択   Shift + クリック : 範囲の角を止める (次のクリックまでを選ぶ)
        //   Ctrl + クリック (ノード) : 選ぶ / 外す
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt) {
            uint32_t pinNode = 0;
            int pin = 0;
            ImVec2 rangeMin, rangeMax;
            if (!range_.HasAnchor() && HitOutputPin(mouse, pinNode, pin)) {
                linking_ = true;
                linkFromOutput_ = true;
                linkNode_ = pinNode;
                linkPin_ = pin;
            } else if (!range_.HasAnchor() && HitInputPin(mouse, pinNode, pin)) {
                linking_ = true;
                if (const MG::Link* existing = graph.LinkInto(pinNode, pin)) {
                    // つながっている入力 : 線を外して、元の出力からつなぎ直す
                    linkFromOutput_ = true;
                    linkNode_ = existing->fromNode;
                    linkPin_ = existing->fromPin;
                    graph.RemoveLink(existing->id);
                    Edited();
                } else {
                    linkFromOutput_ = false;
                    linkNode_ = pinNode;
                    linkPin_ = pin;
                }
            } else if (io.KeyShift || range_.HasAnchor()) {
                // 範囲の角 : 1 回目は止めるだけ、2 回目でその四角のノードを選ぶ (Ctrl も押していれば足す)
                if (range_.Click(ToCanvas(mouse), rangeMin, rangeMax)) SelectInRect(rangeMin, rangeMax, io.KeyCtrl);
            } else if (const uint32_t node = HitNode(mouse)) {
                if (io.KeyCtrl) {
                    // 選ぶ / 外す (動かさない)
                    if (IsSelected(node)) selection_.erase(std::find(selection_.begin(), selection_.end(), node));
                    else selection_.push_back(node);
                    selectedNode_ = selection_.size() == 1 ? selection_.front() : (IsSelected(node) ? node : 0);
                    selectedLink_ = 0;
                } else {
                    if (!IsSelected(node)) SelectOnly(node);
                    else { selectedNode_ = node; selectedLink_ = 0; }
                    // 選んでいるノードをまとめて動かす
                    draggingNode_ = node;
                    const MG::Node* n = graph.Find(node);
                    const ImVec2 c = ToCanvas(mouse);
                    dragOffset_ = ImVec2(c.x - n->x, c.y - n->y);
                    dragOrigins_.clear();
                    for (uint32_t id : selection_) {
                        const MG::Node* s = graph.Find(id);
                        dragOrigins_.push_back(s ? ImVec2(s->x, s->y) : ImVec2(0, 0));
                    }
                }
            } else if (const uint32_t link = HitLink(mouse)) {
                selection_.clear();
                selectedLink_ = link;
                selectedNode_ = 0;
            } else {
                if (!io.KeyCtrl) ClearSelection();
                range_.BeginDrag(ToCanvas(mouse));
            }
        }

        // ---- 四角の範囲選択 (ドラッグを離したとき) ----
        {
            ImVec2 rangeMin, rangeMax;
            if (range_.UpdateDrag(ToCanvas(mouse), rangeMin, rangeMax)) SelectInRect(rangeMin, rangeMax, io.KeyCtrl);
        }

        // ---- ノードを動かす (選んでいる物をまとめて) ----
        if (draggingNode_ != 0) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const MG::Node* dragged = graph.Find(draggingNode_);
                const auto it = std::find(selection_.begin(), selection_.end(), draggingNode_);
                if (dragged && it != selection_.end() && dragOrigins_.size() == selection_.size()) {
                    const ImVec2 origin = dragOrigins_[static_cast<size_t>(it - selection_.begin())];
                    const ImVec2 c = ToCanvas(mouse);
                    float nx = c.x - dragOffset_.x, ny = c.y - dragOffset_.y;
                    if (io.KeyCtrl) { nx = std::round(nx / 20.0f) * 20.0f; ny = std::round(ny / 20.0f) * 20.0f; }
                    const float dx = nx - origin.x, dy = ny - origin.y;
                    bool moved = false;
                    for (size_t i = 0; i < selection_.size(); ++i) {
                        MG::Node* n = graph.Find(selection_[i]);
                        if (!n) continue;
                        const float x = dragOrigins_[i].x + dx, y = dragOrigins_[i].y + dy;
                        if (x != n->x || y != n->y) { n->x = x; n->y = y; moved = true; }
                    }
                    if (moved) Edited();
                }
            } else {
                draggingNode_ = 0;
            }
        }

        // ---- つなぐ (離した所の丸へ) ----
        if (linking_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            uint32_t target = 0;
            int pin = 0;
            if (linkFromOutput_ && HitInputPin(mouse, target, pin)) {
                if (graph.Connect(linkNode_, linkPin_, target, pin)) Edited();
            } else if (!linkFromOutput_ && HitOutputPin(mouse, target, pin)) {
                if (graph.Connect(target, pin, linkNode_, linkPin_)) Edited();
            }
            linking_ = false;
        }

        // ---- 右クリック ----
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && !ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
            contextPos_ = ToCanvas(mouse);
            contextNode_ = HitNode(mouse);
            contextLink_ = contextNode_ ? 0 : HitLink(mouse);
            if (contextNode_) { if (!IsSelected(contextNode_)) SelectOnly(contextNode_); }
            else if (contextLink_) { selection_.clear(); selectedLink_ = contextLink_; selectedNode_ = 0; }
            ImGui::OpenPopup("##mgContext");
        }

        // ---- Delete ----
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            DeleteSelection();
        }

        // ---- 描く ----
        const float grid = 40.0f * zoom_;
        float ox = std::fmod(pan_.x * zoom_, grid); if (ox < 0.0f) ox += grid;
        float oy = std::fmod(pan_.y * zoom_, grid); if (oy < 0.0f) oy += grid;
        for (float x = ox; x < avail.x; x += grid)
            dl->AddLine(ImVec2(canvasMin_.x + x, canvasMin_.y), ImVec2(canvasMin_.x + x, canvasMax_.y), IM_COL32(255, 255, 255, 12));
        for (float y = oy; y < avail.y; y += grid)
            dl->AddLine(ImVec2(canvasMin_.x, canvasMin_.y + y), ImVec2(canvasMax_.x, canvasMin_.y + y), IM_COL32(255, 255, 255, 12));

        for (const MG::Link& l : graph.links) DrawLink(dl, l);
        for (const MG::Node& n : graph.nodes) DrawNode(dl, n);
        range_.Draw(dl, [this](const ImVec2& p) { return ToScreen(p); }, ToCanvas(mouse));

        // つないでいる途中 : 丸からマウスまで仮の線
        if (linking_) {
            if (const MG::Node* n = graph.Find(linkNode_)) {
                const ImVec2 a = linkFromOutput_ ? OutputPin(*n, linkPin_) : InputPin(*n, linkPin_);
                const float k = (std::max)(40.0f * zoom_, std::fabs(mouse.x - a.x) * 0.5f);
                if (linkFromOutput_) dl->AddBezierCubic(a, ImVec2(a.x + k, a.y), ImVec2(mouse.x - k, mouse.y), mouse, IM_COL32(255, 200, 60, 255), 2.5f * zoom_);
                else dl->AddBezierCubic(mouse, ImVec2(mouse.x + k, mouse.y), ImVec2(a.x - k, a.y), a, IM_COL32(255, 200, 60, 255), 2.5f * zoom_);
            }
        }

        dl->AddText(ImVec2(canvasMin_.x + 8.0f, canvasMax_.y - 20.0f), IM_COL32(150, 150, 165, 180),
            "右クリック : ノードを足す   丸から丸へ : つなぐ   ドラッグ / Shift+クリック : 範囲選択   Ctrl+Z / Y : 戻す / やり直す   Ctrl+C / V : コピー / 貼り付け   中ボタン / Alt+ドラッグ : 動かす");
        dl->PopClipRect();

        // ノードの説明 (ヘッダーにマウスを乗せたとき)
        if (hovered && !linking_ && draggingNode_ == 0) {
            if (const uint32_t id = HitNode(mouse)) {
                const MG::Node* n = graph.Find(id);
                ImVec2 mn, mx;
                NodeRect(*n, mn, mx);
                if (mouse.y <= mn.y + kHeaderH * zoom_) ImGui::SetTooltip("%s", MG::GetDef(n->kind).help);
            }
        }

        // ---- 右クリックのメニュー ----
        if (ImGui::BeginPopup("##mgContext")) {
            if (contextNode_ != 0) {
                const MG::Node* n = graph.Find(contextNode_);
                if (n && !IsOutputKind(n->kind)) {
                    if (ImGui::MenuItem("複製")) {
                        MG::Node copy = *n;
                        const uint32_t id = graph.AddNode(copy.kind, copy.x + 30.0f, copy.y + 30.0f);
                        if (MG::Node* added = graph.Find(id)) {
                            added->inputs = copy.inputs;
                            added->value = copy.value;
                            added->texture = copy.texture;
                            added->textureMode = copy.textureMode;
                        }
                        SelectOnly(id);
                        Edited();
                    }
                    if (ImGui::MenuItem("コピー", "Ctrl+C")) CopySelection();
                    if (ImGui::MenuItem(selection_.size() > 1 ? "選んでいる物を消す" : "消す", "Delete")) DeleteSelection();
                } else {
                    ImGui::TextDisabled("出力ノードは消せません");
                }
            } else if (contextLink_ != 0) {
                if (ImGui::MenuItem("線を消す", "Delete")) DeleteSelection();
            } else {
                if (!Clipboard(domain_).nodes.empty() && ImGui::MenuItem("貼り付け", "Ctrl+V")) PasteClipboard();
                ImGui::TextDisabled("ノードを足す");
                ImGui::Separator();
                for (const char* category : MG::Categories(domain_)) {
                    if (!ImGui::BeginMenu(category)) continue;
                    for (MG::Kind kind : MG::AddableKinds()) {
                        const MG::NodeDef& def = MG::GetDef(kind);
                        if (std::string(def.category) != category || !MG::InDomain(kind, domain_)) continue;
                        if (ImGui::MenuItem(def.label)) {
                            const uint32_t id = graph.AddNode(kind, contextPos_.x - kNodeW * 0.5f, contextPos_.y - kHeaderH * 0.5f);
                            SelectOnly(id);
                            Edited();
                        }
                        if (ImGui::IsItemHovered() && def.help) ImGui::SetTooltip("%s", def.help);
                    }
                    ImGui::EndMenu();
                }
            }
            ImGui::EndPopup();
        }
    }

} // namespace EGGEngine

#endif
