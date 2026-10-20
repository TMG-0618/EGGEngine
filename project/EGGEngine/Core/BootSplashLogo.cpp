#include "EGGEngine/Core/BootSplashLogo.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objidl.h>
#include <gdiplus.h>

namespace EGGEngine {

    namespace {
        constexpr int kParticleCount = 3200;
        constexpr int kDustCount = 170;
        constexpr int kReflection = 26;         // 床に映る高さ (ピクセル)

        float Clamp01(float v) { return (std::clamp)(v, 0.0f, 1.0f); }
        float SmoothStep(float a, float b, float v) { const float t = Clamp01((v - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
        float Hash(float p) {
            p = p * 0.1031f; p -= std::floor(p);
            p *= p + 33.33f;
            p *= p + p;
            return p - std::floor(p);
        }
        uint32_t HashInt(uint32_t x) {
            x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
            return x;
        }
    }

    bool BootSplashLogo::ReadImage(const std::wstring& path, std::vector<uint32_t>& out) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return false;
        std::unique_ptr<Gdiplus::Bitmap> bitmap(Gdiplus::Bitmap::FromFile(path.c_str()));
        if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok) return false;
        if (static_cast<int>(bitmap->GetWidth()) != kWidth || static_cast<int>(bitmap->GetHeight()) != kHeight) return false;
        Gdiplus::Rect rect(0, 0, kWidth, kHeight);
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) return false;
        out.resize(static_cast<size_t>(kWidth) * kHeight);
        for (int y = 0; y < kHeight; ++y) {
            const uint32_t* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride);
            std::copy(row, row + kWidth, out.begin() + static_cast<ptrdiff_t>(y) * kWidth);
        }
        bitmap->UnlockBits(&data);
        return true;
    }

    bool BootSplashLogo::Load(const std::wstring& directory) {
        std::vector<uint32_t> background, dark, chrome, order;
        const std::filesystem::path dir(directory);
        if (!ReadImage((dir / L"splash_background.png").wstring(), background) || !ReadImage((dir / L"splash_dark.png").wstring(), dark) ||
            !ReadImage((dir / L"splash_chrome.png").wstring(), chrome) || !ReadImage((dir / L"splash_order.png").wstring(), order)) {
            return false;
        }
        const size_t count = static_cast<size_t>(kWidth) * kHeight;
        background_.resize(count * 3);
        dark_.resize(count * 4);
        chrome_.resize(count * 4);
        order_.resize(count);
        auto channel = [](uint32_t c, int shift) { return static_cast<float>((c >> shift) & 0xFFu) / 255.0f; };
        for (size_t i = 0; i < count; ++i) {
            for (int k = 0; k < 3; ++k) background_[i * 3 + k] = channel(background[i], 16 - k * 8);
            for (int k = 0; k < 3; ++k) {
                dark_[i * 4 + k] = channel(dark[i], 16 - k * 8);
                chrome_[i * 4 + k] = channel(chrome[i], 16 - k * 8);
            }
            dark_[i * 4 + 3] = channel(dark[i], 24);
            chrome_[i * 4 + 3] = channel(chrome[i], 24);
            order_[i] = channel(order[i], 16);
        }
        frame_.assign(count * 3, 0.0f);
        logo_.assign(count * 4, 0.0f);
        CreateParticles();
        loaded_ = true;
        return true;
    }

    void BootSplashLogo::CreateParticles() {
        std::mt19937 random(2026u);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        // 届く所 : ロゴの形の中から選ぶ
        std::vector<int> candidates;
        for (int i = 0; i < kWidth * kHeight; ++i) if (chrome_[static_cast<size_t>(i) * 4 + 3] > 0.35f) candidates.push_back(i);
        particles_.clear();
        if (candidates.empty()) return;
        std::uniform_int_distribution<size_t> pick(0, candidates.size() - 1);
        for (int i = 0; i < kParticleCount; ++i) {
            const int index = candidates[pick(random)];
            Particle p;
            p.tx = static_cast<float>(index % kWidth) + uni(random);
            p.ty = static_cast<float>(index / kWidth) + uni(random);
            p.order = order_[static_cast<size_t>(index)];
            if (uni(random) < 0.78f) {          // ほとんどは右の外から
                p.sx = 670.0f + uni(random) * 160.0f;
                p.sy = -60.0f + uni(random) * 330.0f;
            } else {                            // 少しは左上の外から
                p.sx = -140.0f + uni(random) * 110.0f;
                p.sy = -80.0f + uni(random) * 180.0f;
            }
            p.seed = uni(random);
            p.bright = 0.35f + uni(random) * 0.6f;
            p.kind = uni(random) < 0.2f ? 2 : 0;
            particles_.push_back(p);
        }
        for (int i = 0; i < kDustCount; ++i) {
            Particle p;
            p.sx = p.tx = uni(random) * kWidth;
            p.sy = p.ty = uni(random) * kHeight;
            p.order = 0.0f;
            p.seed = uni(random);
            p.bright = 0.08f + uni(random) * 0.22f;
            p.kind = 1;
            particles_.push_back(p);
        }
    }

    // kFlight 秒前のゲージ (今飛び立った粒子が届く頃に、そこがクロームになる)
    float BootSplashLogo::DelayedProgress(double now) {
        const double when = now - kFlight;
        float value = 0.0f;
        for (const auto& [time, progress] : history_) {
            if (time > when) break;
            value = progress;
        }
        while (history_.size() > 2 && history_[1].first < when - 0.5) history_.erase(history_.begin());
        return value;
    }

    bool BootSplashLogo::ParticlePosition(const Particle& p, double now, float& x, float& y, float& intensity) const {
        const float h1 = Hash(p.seed * 911.0f), h2 = Hash(p.seed * 577.0f + 3.0f), h3 = Hash(p.seed * 313.0f + 7.0f);
        if (p.kind == 1) {
            // 漂うちり : ゆっくり右へ流れる (画面の端で反対側へ回る)
            const float t = static_cast<float>(now - start_);
            x = std::fmod(p.sx + t * (6.0f + h1 * 14.0f), static_cast<float>(kWidth + 40)) - 20.0f;
            y = p.sy + std::sin(t * 0.8f + p.seed * 40.0f) * 6.0f - t * 1.5f;
            intensity = p.bright * SmoothStep(0.0f, 1.2f, t) * (0.55f + 0.45f * std::sin(t * (2.0f + h2 * 3.0f) + p.seed * 60.0f));
            return intensity > 0.002f;
        }
        if (p.launch < 0.0) return false;
        const float s = static_cast<float>(now - p.launch) / kFlight;
        if (s <= 1.0f) {
            // 飛んでくる : 近づくほどゆっくり。遠いほど大きく渦を巻く
            const float e = 1.0f - std::pow(1.0f - Clamp01(s), 2.4f);
            const float amp = (10.0f + h1 * 38.0f) * std::pow(1.0f - e, 1.2f);
            x = p.sx + (p.tx - p.sx) * e + std::sin(p.seed * 40.0f + s * (5.0f + h2 * 4.0f)) * amp;
            y = p.sy + (p.ty - p.sy) * e + std::cos(p.seed * 23.0f + s * (4.0f + h3 * 3.0f)) * amp;
            intensity = p.bright * SmoothStep(0.0f, 0.15f, s) * (0.45f + 1.2f * e * e);
            return true;
        }
        const float tau = static_cast<float>(now - p.launch) - kFlight;
        if (p.kind == 0) {
            // 溶け込む : 一瞬光って消える
            if (tau > 0.12f) return false;
            x = p.tx; y = p.ty;
            intensity = p.bright * (1.0f - tau / 0.12f) * (1.0f + 4.0f * std::exp(-tau * 40.0f));
            return true;
        }
        // 跳ね返ってちりになり、風に流されながら落ちる
        const float life = 0.8f + h1 * 1.6f;
        if (tau > life) return false;
        const float k = tau / (1.0f + tau);
        x = p.tx + (h3 - 0.35f) * 40.0f * k + 26.0f * std::pow(tau, 1.6f) * (0.4f + h2);
        y = p.ty - (12.0f + h1 * 26.0f) * k + 18.0f * tau * tau;
        intensity = p.bright * 0.6f * std::pow(1.0f - tau / life, 1.5f) * (1.0f + 3.0f * std::exp(-tau * 25.0f));
        return true;
    }

    // 粒を 1 つ足す (2 x 2 ピクセルに分けて、なめらかに動いて見えるように)
    void BootSplashLogo::Splat(float x, float y, float intensity, float scale) {
        const float fx = x - 0.5f, fy = y - 0.5f;
        const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
        const float ax = fx - x0, ay = fy - y0;
        const float weights[4] = { (1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay };
        static const float kColor[3] = { 0.85f, 0.92f, 1.0f };
        for (int i = 0; i < 4; ++i) {
            const int px = x0 + (i & 1), py = y0 + (i >> 1);
            if (px < 0 || py < 0 || px >= kWidth || py >= kHeight) continue;
            float* c = &frame_[(static_cast<size_t>(py) * kWidth + px) * 3];
            const float v = intensity * weights[i] * scale;
            for (int k = 0; k < 3; ++k) c[k] += v * kColor[k];
        }
    }

    void BootSplashLogo::Render(double now, float progress, double completeAt, std::vector<uint32_t>& pixels) {
        const size_t count = static_cast<size_t>(kWidth) * kHeight;
        pixels.resize(count);
        if (!loaded_) { std::fill(pixels.begin(), pixels.end(), 0xFF000000u); return; }
        if (start_ < 0.0) start_ = now;
        ++frameIndex_;
        history_.emplace_back(now, progress);

        // ---- 粒子を飛ばす : ゲージがその粒子の順番まで来たら ----
        for (Particle& p : particles_) {
            if (p.kind != 1 && p.launch < 0.0 && (p.order <= progress || progress >= 1.0f)) p.launch = now;
        }
        const float reveal = DelayedProgress(now);          // ここまでクロームになっている
        const float fade = SmoothStep(0.0f, 0.6f, static_cast<float>(now - start_));
        // 終わった後 : 細い光がロゴを横切る
        float sweepX = -1000.0f, sweepPower = 0.0f;
        if (completeAt >= 0.0) {
            const float s = static_cast<float>(now - completeAt - kFlight) / kSweepLength;
            if (s > 0.0f && s < 1.0f) {
                sweepX = -80.0f + s * 820.0f;
                sweepPower = std::sin(s * 3.14159265f);
            }
        }

        // ---- ロゴ : 黒い形 → (光る帯) → クローム ----
        for (int y = 0; y <= kFloorY && y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const size_t i = static_cast<size_t>(y) * kWidth + x;
                float* out = &logo_[i * 4];
                const float a = chrome_[i * 4 + 3];
                const float* d = &dark_[i * 4];
                const float* c = &chrome_[i * 4];
                const float o = order_[i];
                const float formed = reveal > 0.0f ? SmoothStep(o - 0.012f, o + 0.03f, reveal) : 0.0f;
                for (int k = 0; k < 3; ++k) out[k] = (d[k] * (1.0f - formed) + c[k] * formed) * fade;
                out[3] = a;
                if (a <= 0.0f) continue;
                float add = 0.0f;
                if (reveal > 0.0f) {
                    const float rel = reveal - o;
                    add += std::exp(-((rel - 0.006f) / 0.016f) * ((rel - 0.006f) / 0.016f)) * 0.85f;      // 届いた瞬間の光る帯
                    if (rel > 0.0f && rel < 0.06f && (HashInt(static_cast<uint32_t>(i) * 9781u + frameIndex_ / 2u) & 1023u) < 22u) {
                        add += (1.0f - rel / 0.06f) * 0.9f;                                                    // 集まりたてのきらめき
                    }
                }
                if (sweepPower > 0.0f) {
                    const float dx = (static_cast<float>(x) + 0.35f * static_cast<float>(y) - sweepX) / 12.0f;
                    add += std::exp(-dx * dx) * sweepPower * 0.65f * formed;
                }
                for (int k = 0; k < 3; ++k) out[k] += add * a * (k == 2 ? 1.0f : 0.92f);
            }
        }

        // ---- 部屋 + ロゴ + 床に映ったロゴ ----
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const size_t i = static_cast<size_t>(y) * kWidth + x;
                float* f = &frame_[i * 3];
                const float* b = &background_[i * 3];
                if (y <= kFloorY) {
                    const float* l = &logo_[i * 4];
                    for (int k = 0; k < 3; ++k) f[k] = b[k] * fade * (1.0f - l[3]) + l[k];
                } else {
                    for (int k = 0; k < 3; ++k) f[k] = b[k] * fade;
                    const int dy = y - kFloorY;
                    if (dy < kReflection) {
                        const int source = kFloorY - dy;
                        const float w = 0.3f * (1.0f - static_cast<float>(dy) / kReflection) * (1.0f - static_cast<float>(dy) / kReflection);
                        const float* l = &logo_[(static_cast<size_t>(source) * kWidth + x) * 4];
                        for (int k = 0; k < 3; ++k) f[k] += l[k] * w;
                    }
                }
            }
        }

        // ---- 粒子 (動いた向きに少し伸ばす) + 床に映った粒子 ----
        for (const Particle& p : particles_) {
            float x, y, intensity, px, py, pi;
            if (!ParticlePosition(p, now, x, y, intensity)) continue;
            if (!ParticlePosition(p, now - 0.02, px, py, pi)) { px = x; py = y; }
            intensity *= fade;
            for (int s = 0; s < 3; ++s) {
                const float t = static_cast<float>(s) / 3.0f;
                const float sx = x + (px - x) * t, sy = y + (py - y) * t;
                Splat(sx, sy, intensity, s == 0 ? 0.9f : 0.35f);
                if (sy < kFloorY && sy > kFloorY - kReflection) {
                    const float k = 1.0f - (kFloorY - sy) / kReflection;
                    Splat(sx, 2.0f * kFloorY - sy, intensity, 0.18f * k);
                }
            }
        }

        // ---- 32bit の画像へ ----
        for (size_t i = 0; i < count; ++i) {
            const float* f = &frame_[i * 3];
            auto byte = [](float v) { return static_cast<uint32_t>(Clamp01(v) * 255.0f + 0.5f); };
            pixels[i] = 0xFF000000u | (byte(f[0]) << 16) | (byte(f[1]) << 8) | byte(f[2]);
        }
    }

} // namespace EGGEngine
