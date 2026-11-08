#pragma once
// ============================================================
// BootSplashLogo : エディタの起動画面 (BootSplash) の絵。Release の 3D ロゴの起動演出 (LogoIntro3D) と同じ見た目を 2D で
//
//   暗い部屋に、限りなく黒に近いロゴの形だけが置いてある。準備が進むと (ゲージ)、画面の外から細かい粒子が飛んできて、
//   届いた所から順に (エンブレムは下から上へ、文字は左から右へ) 光って、磨かれたクロームのロゴになっていく。
//   準備が終わると残りが一気に集まり、細い光がロゴを横切る。床にロゴと粒子がうっすら映る。
//
//   絵は CPU で 1 枚の画像 (640 x 360) に描く (別スレッドの GDI+ のウィンドウなので、GPU は使わない)。
//   画像 : EngineResources/Textures/Splash/ (3D ロゴから作った物)
//     splash_background.png : 部屋 / splash_dark.png : 黒いロゴ / splash_chrome.png : クロームのロゴ (光のにじみ込み)
//     splash_order.png : ロゴの各点がクロームになる順番 (0 = 最初、255 = 最後)
//     (dark / chrome の色は「透明度を掛け済み」。背景 × (1 - a) + 色 で重ねる)
// ============================================================
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace EGGEngine {

    class BootSplashLogo {
    public:
        static constexpr int kWidth = 640;
        static constexpr int kHeight = 360;
        static constexpr float kFlight = 0.85f;             // 粒子が飛んでくる秒数
        static constexpr float kSweepLength = 1.1f;         // 終わった後、光がロゴを横切る秒数
        // 準備が終わってから、ロゴが完成して光が横切り終わるまでの秒数
        static constexpr float kCompleteLength = kFlight + kSweepLength;

        // 画像を読む (GDI+ を始めた後に呼ぶ)。揃っていなければ false
        bool Load(const std::wstring& directory);
        // 1 枚描く。now : 秒 / progress : ゲージ (0〜1) / completeAt : ゲージが満タンになった時刻 (まだなら < 0)
        // pixels : kWidth x kHeight の 32bit ARGB (0xAARRGGBB)
        void Render(double now, float progress, double completeAt, std::vector<uint32_t>& pixels);
        // 床の線 (ロゴの文字の一番下) の y
        static constexpr int kFloorY = 236;

    private:
        struct Particle {
            float tx, ty;           // 届く所
            float sx, sy;           // 飛び立つ所 (画面の外)
            float order;            // この順番まで進んだら飛び立つ
            float seed;
            float bright;
            int kind;               // 0 = 溶け込む / 1 = 漂うちり / 2 = 跳ね返ってちりになる
            double launch = -1.0;   // 飛び立った時刻
        };

        bool ReadImage(const std::wstring& path, std::vector<uint32_t>& out);
        void CreateParticles();
        float DelayedProgress(double now);
        // 粒子の位置 (見えないなら false)
        bool ParticlePosition(const Particle& p, double now, float& x, float& y, float& intensity) const;
        void Splat(float x, float y, float intensity, float scale);

        std::vector<float> background_;     // rgb (0〜1)
        std::vector<float> dark_, chrome_;  // rgba (rgb は透明度を掛け済み)
        std::vector<float> order_;
        std::vector<float> frame_;          // 描いている途中の画像 (rgb)
        std::vector<float> logo_;           // ロゴだけ (rgba。床の映り込みに使う)
        std::vector<Particle> particles_;
        std::vector<std::pair<double, float>> history_;     // (時刻, ゲージ) : 少し前のゲージを知るため
        double start_ = -1.0;
        uint32_t frameIndex_ = 0;
        bool loaded_ = false;
    };

} // namespace EGGEngine
