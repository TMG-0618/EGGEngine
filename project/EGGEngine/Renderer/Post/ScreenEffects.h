#pragma once
// ============================================================
// ScreenEffects : ポストエフェクトグラフ (PostEffect コンポーネント) を、シーンの画面に順に掛ける
//
//   SceneObjectManager::Draw が、半透明の物・パーティクルの後、UI の前に Render を予約する
//   (UI・シーン遷移の幕・起動画面には掛からない)。1 つのエフェクトごとに:
//     1. Object の PostEffect なら、付けたオブジェクト (と子) の形をマスク (R8) に描く
//        (シーンの奥行きと比べるので、手前の物に隠れた所はマスクに入らない)
//     2. 今の画面をコピーして (それを t0 で読む)、グラフのシェーダーで画面に書き戻す
//        奥行き (t1) は深度バッファをそのまま読む (書き込みの状態から、読む状態に一時的に変える)
//
//   RenderPreview : エディタの Post Effect Graph ウィンドウのプレビュー。
//     エフェクトを掛ける前の画面 (このフレームにエフェクトを掛けていれば、その前に取っておいた物) に、
//     グラフを画面全体として掛けて、自分の画像に描く
// ============================================================
#include <cstdint>
#include <functional>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

namespace EGGEngine {

    class Camera;
    class PostEffectAsset;

    class ScreenEffects {
    public:
        // シーンの画面 (RenderTexture) と同じ形式
        static constexpr DXGI_FORMAT kColorFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        static constexpr DXGI_FORMAT kMaskFormat = DXGI_FORMAT_R8_UNORM;
        static constexpr int kMaxSlots = 256;

        // シェーダーの PostEffectConstants (PostEffectGraph.hlsli) と 1:1
        struct Constants {
            float size[4] = {};     // xy = 1 ピクセル (UV)、zw = ピクセル数
            float time[4] = {};     // x = 秒、y = sin(秒)、z = nearZ、w = farZ
            float info[4] = {};     // x = 強さ、y = マスクあり、z = 横 / 縦、w = 乱数用のフレーム番号
            float params[4] = {};   // paramA〜paramD
            float v[kMaxSlots][4] = {};
        };
        static_assert(sizeof(Constants) == 16 * (4 + kMaxSlots), "PostEffectGraph.hlsli の PostEffectConstants と大きさを合わせること");

        // 1 つのエフェクト
        struct Request {
            PostEffectAsset* asset = nullptr;
            float intensity = 1.0f;
            float params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            // Object の PostEffect : マスクに形を描く (viewProjection と、マスク用のパイプラインを渡すので Model::DrawSilhouette で描く)。
            // 空なら画面全体 (マスク = 1)
            std::function<void(D3D12_GPU_VIRTUAL_ADDRESS viewProjection, ID3D12PipelineState* maskPipeline)> drawMask;
        };

        static ScreenEffects& Get();

        /// <summary>シーンの画面に effects を順に掛ける (シーンの画面に描いている途中に呼ぶ。描き終わったら描画先を戻す)</summary>
        void Render(const std::vector<Request>& effects, const Camera& camera);

        /// <summary>
        /// プレビュー : エフェクトを掛ける前の画面に asset を画面全体として掛け、自分の画像に描く (ImGui を組み立てている間に呼ぶ)。
        /// 描き終わったら描画先をバックバッファに戻す。戻り値 = ImGui::Image に渡す画像 (描けなければ ptr = 0)
        /// </summary>
        D3D12_GPU_DESCRIPTOR_HANDLE RenderPreview(PostEffectAsset* asset, float intensity, const float params[4], uint32_t width, uint32_t height);
        /// <summary>このフレームの、エフェクトを掛ける前の画面の大きさ (プレビューの縦横比に使う)</summary>
        void GetSourceSize(uint32_t& width, uint32_t& height) const;

        ID3D12RootSignature* GetRootSignature();
        ID3D12PipelineState* GetMaskPipelineState();

        /// <summary>エンジンの終了時 (DirectXCommon::Finalize の前) に呼ぶ</summary>
        void Finalize();

    private:
        ScreenEffects() = default;

        struct Target {
            Microsoft::WRL::ComPtr<ID3D12Resource> resource;
            D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
            D3D12_GPU_DESCRIPTOR_HANDLE srv{};
            uint32_t srvIndex = UINT32_MAX;
            uint32_t width = 0, height = 0;
            D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        };
        struct Grave {
            uint64_t frame;
            Target target;
        };
        enum RtvSlot : UINT { kRtvMask = 0, kRtvPreview = 1, kRtvCount = 2 };

        void EnsureCommon();
        void EnsureTargets(uint32_t width, uint32_t height);
        void EnsureDepthView();
        void CreateTarget(Target& target, uint32_t width, uint32_t height, DXGI_FORMAT format, UINT rtvSlot, const wchar_t* name);
        void ReleaseTarget(Target& target);
        void Transition(Target& target, D3D12_RESOURCE_STATES after);
        void TransitionResource(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);
        D3D12_GPU_VIRTUAL_ADDRESS PushConstants(const Constants& constants);
        void FillFrame(Constants& c, uint32_t width, uint32_t height, float intensity, const float params[4], bool mask) const;
        // 全画面の三角形を 1 枚描く (t0 = source)
        void DrawPass(PostEffectAsset& asset, D3D12_CPU_DESCRIPTOR_HANDLE rtv, uint32_t width, uint32_t height,
            D3D12_GPU_VIRTUAL_ADDRESS constants, D3D12_GPU_DESCRIPTOR_HANDLE source);

        Target copy_;           // 今の画面のコピー (エフェクトが読む)
        Target raw_;            // エフェクトを掛ける前の画面 (プレビュー用)
        Target mask_;           // Object の PostEffect のマスク
        Target preview_;        // プレビューの描画先
        uint64_t rawFrame_ = UINT64_MAX;
        std::vector<Grave> graves_;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_;
        UINT rtvDescriptorSize_ = 0;

        // 深度バッファの SRV (深度バッファが作り直されたら、同じ番号に作り直す)
        Microsoft::WRL::ComPtr<ID3D12Resource> depthResource_;    // 参照を持つ (作り直された物が同じアドレスになって、見分けられなくなるのを防ぐ)
        uint32_t depthSrvIndex_ = UINT32_MAX;
        D3D12_CPU_DESCRIPTOR_HANDLE depthSrvCpu_{};
        D3D12_GPU_DESCRIPTOR_HANDLE depthSrv_{};

        // 最後に描いたカメラの nearZ / farZ (プレビューで使う)
        float nearZ_ = 0.1f, farZ_ = 100.0f;

        static constexpr int kConstantSlots = 48;
        static constexpr size_t kConstantStride = (sizeof(Constants) + 255) & ~size_t(255);
        Microsoft::WRL::ComPtr<ID3D12Resource> constantsResource_;
        uint8_t* constantsMapped_ = nullptr;
        int constantCursor_ = 0;
        uint64_t constantFrame_ = UINT64_MAX;

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> maskPipeline_;
    };

} // namespace EGGEngine
