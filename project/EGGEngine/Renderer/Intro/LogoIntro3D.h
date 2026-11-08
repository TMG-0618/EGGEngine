#pragma once
// ============================================================
// LogoIntro3D : Release (exe) の起動演出の 3D ロゴ
//
//   真っ暗な部屋に、限りなく黒に近いロゴ (割れた卵 + 煙のエンブレムと「EGG ENGINE」) の形だけが置いてある。
//   画面の外から細かい粒子が渦を巻きながら飛んできて、ロゴの表面の決まった点に届く。届いた所から順に
//   (エンブレムは下から上へ、文字は左から右へ)、光ってざらついた面 → 磨かれたクロームに変わっていく。
//   一部の粒子は跳ね返ってちりになり、風に流されながら落ちていく。最後に細い光がロゴを横切る。
//   濡れた床にロゴと粒子が映る。HDR + ブルーム (PostProcess) で描く。
//
//   データ : EngineResources/Logo3D/EGGLogoIntro.bin (形・粒子。ツールで作った物)
//            EngineResources/Logo3D/EGGLogo_*_Normal.png / *_MetallicRoughness.png (凹凸・粗さ)
//   シェーダ : EngineResources/Shaders/LogoIntro*.hlsl
// ============================================================
#include <cstdint>
#include <wrl.h>
#include <d3d12.h>

namespace EGGEngine {

    class LogoIntro3D {
    public:
        static constexpr float kHold = 5.8f;    // ロゴが消え始める時刻 (飛ばすとここへ)
        static constexpr float kEnd = 6.5f;     // ロゴが消え終わる時刻

        // データ・テクスチャ・パイプラインを用意する (描画の外で呼ぶ)。無ければ false (2D の演出を使う)
        bool Load();
        bool IsReady() const { return ready_; }
        // t 秒の絵を、今のフレームのシーンの画面に描く (画面全体を覆う)
        void Render(float t);
        void Finalize();

    private:
        struct Constants {
            float viewProjection[16];
            float cameraPosition[3];
            float time;
            float screenSize[2];
            float floorY;
            float mirror;
            float intensity;
            float sweep;
            float fade;
            float focal;
        };
        static_assert(sizeof(Constants) == 112, "LogoIntro.hlsli の IntroConstants と大きさを合わせること");

        bool LoadData();
        bool CreatePipelines();
        D3D12_GPU_VIRTUAL_ADDRESS WriteConstants(int slot, const Constants& constants);
        void DrawLogo(D3D12_GPU_VIRTUAL_ADDRESS constants);
        void DrawParticles(D3D12_GPU_VIRTUAL_ADDRESS constants);

        static constexpr int kSlotsPerFrame = 2;    // 0 = そのまま、1 = 床に映った姿
        static constexpr int kFrames = 3;           // GPU がまだ使っているかもしれないので、フレームごとにずらす
        static constexpr size_t kConstantStride = 256;

        bool ready_ = false;
        bool tried_ = false;
        uint32_t vertexCount_ = 0, indexCount_ = 0, particleCount_ = 0;
        uint32_t submesh_[2][2] = {};       // [エンブレム / 文字] の (最初の番号, 数)
        float floorY_ = 0.0f;
        uint32_t textures_[2][2] = {};      // [エンブレム / 文字][凹凸 / 粗さ]
        Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer_, indexBuffer_, particleBuffer_, constantBuffer_;
        D3D12_VERTEX_BUFFER_VIEW vbView_{};
        D3D12_INDEX_BUFFER_VIEW ibView_{};
        uint8_t* constantsMapped_ = nullptr;
        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> backgroundPSO_, floorPSO_, meshPSO_, particlePSO_;
    };

} // namespace EGGEngine
