#include "EGGEngine/Core/EggIntroAnimation.h"

#include <algorithm>
#include <cmath>

namespace EGGEngine {
namespace EggIntro {

    namespace {
        constexpr float kPi = 3.14159265358979f;
        float Clamp01(float v) { return (std::clamp)(v, 0.0f, 1.0f); }
        float Smooth(float t) { t = Clamp01(t); return t * t * (3.0f - 2.0f * t); }
        float EaseOut(float t) { t = Clamp01(t); return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
        float EaseIn(float t) { t = Clamp01(t); return t * t * t; }
        float Lerp(float a, float b, float t) { return a + (b - a) * t; }

        // 画像そのものの大きさ (title / subtitle の縦横の比に使う)
        constexpr float kTitleW = 1051.0f, kTitleH = 153.0f;
        constexpr float kSubtitleW = 589.0f, kSubtitleH = 70.0f;

        // ---- 殻が開いてロゴが落ちてくる (共通) ----
        constexpr float kSplit = 0.35f;     // 殻が開ききるまで
        constexpr float kDropStart = 0.12f; // 開き始めてから、ロゴが落ち始めるまで
        constexpr float kDrop = 0.45f;      // 落ちている時間
        constexpr float kLand = 0.3f;       // 着地してつぶれて戻る時間
        constexpr float kOpenLength = kDropStart + kDrop + kLand;

        // u : 開き始めてからの秒数。卵は横 (90 度) で (ex, ey)。ロゴは (tx, ty) に、幅 titleWidth で着地する
        void OpenAndDrop(float u, float ex, float ey, float ew, float eh, float tx, float ty, float titleWidth, float glowSize, std::vector<Item>& out) {
            const float titleHeight = titleWidth * kTitleH / kTitleW;
            const float d = u - kDropStart;
            // 光 (着地したとき、ロゴの後ろでぱっと光る)
            if (d > kDrop) {
                const float l = d - kDrop;
                const float glow = Clamp01(l / 0.06f) * (1.0f - 0.5f * Smooth((l - 0.06f) / 0.5f));
                const float size = glowSize * Lerp(0.5f, 1.0f, EaseOut(l / 0.3f));
                out.push_back({ kGlow, tx, ty, size, size, 0.0f, glow });
            }
            // ロゴ (殻の中から出てくるように、殻より先に描く)
            if (d > 0.0f) {
                const float f = Clamp01(d / kDrop);
                float y = Lerp(ey, ty, f * f);                      // 重力で落ちる
                const float s = Lerp(0.25f, 1.0f, EaseOut(f));
                float sx = s * (f < 1.0f ? 0.9f : 1.0f), sy = s * (f < 1.0f ? 1.15f : 1.0f);    // 落ちる間は少し縦に伸びる
                if (f >= 1.0f) {
                    const float l = Clamp01((d - kDrop) / kLand);
                    const float b = std::sin(l * kPi) * (1.0f - l);   // 着地でつぶれて戻る
                    sx = 1.0f + 0.16f * b;
                    sy = 1.0f - 0.2f * b;
                }
                const float h = titleHeight * sy;
                y += (titleHeight - h) * 0.5f * (f >= 1.0f ? 1.0f : 0.0f);   // つぶれるときは下 (地面) に付けたまま
                out.push_back({ kTitle, tx, y, titleWidth * sx, h, 0.0f, Clamp01(d / 0.08f) });
            }
            // 殻 : 横のまま左右へ開き、口を下へ向ける (目玉焼きを割るとき)。開いたら消える
            const float k = EaseOut(u / kSplit);
            const float shell = 1.0f - Smooth((u - 0.35f) / 0.45f);
            out.push_back({ kEggTop, ex + 0.42f * ew * k, ey - 0.10f * eh * k, ew, eh, 90.0f - 40.0f * k, shell });
            out.push_back({ kEggBottom, ex - 0.42f * ew * k, ey - 0.10f * eh * k, ew, eh, 90.0f + 40.0f * k, shell });
        }

        // 打ち付けた瞬間につぶれる (tap からの経過 d、長さ length)
        void Squash(float d, float length, float amount, float& sx, float& sy) {
            if (d < 0.0f || d >= length) return;
            const float k = std::sin(d / length * kPi) * amount;
            sx *= 1.0f + k;
            sy *= 1.0f - k;
        }

        // ---- Release の時間割 ----
        constexpr float kIn = 0.6f, kTilt = 1.1f, kTap2 = 1.45f, kLift0 = 1.6f, kLift1 = 2.1f, kOpen = 2.4f;
        constexpr float kEggW = 168.0f, kEggH = 210.0f;
        constexpr float kFloor = 655.0f, kHoldY = 190.0f;

        // ---- 起動画面の時間割 ----
        constexpr float kSEggW = 84.0f, kSEggH = 105.0f;
        constexpr float kSFloor = 186.0f, kSHoldY = 92.0f;
        constexpr float kKnockCycle = 1.0f;     // コン、コン、(休み) を繰り返す
        constexpr float kSLift = 0.25f;
    }

    const char* FileName(Image image) {
        static const char* kNames[kImageCount] = { "egg", "egg_top", "egg_bottom", "crack1", "crack2", "crack3", "crack4", "crack5",
                                                    "glow", "title", "subtitle", nullptr };
        return image >= 0 && image < kImageCount ? kNames[image] : nullptr;
    }

    void Release(float t, std::vector<Item>& out) {
        out.clear();
        const float fade = 1.0f - Smooth((t - kReleaseHold) / (kReleaseEnd - kReleaseHold));
        const float lieY = kFloor - kEggW * 0.5f;
        float x = 640.0f, y = 330.0f, rotation = 0.0f, sx = 1.0f, sy = 1.0f, alpha = 1.0f;
        if (t < kIn) {
            const float u = EaseOut(t / kIn);
            alpha = u;
            sx = sy = Lerp(0.85f, 1.0f, u);
        } else if (t < kTilt) {
            const float u = (t - kIn) / (kTilt - kIn);
            rotation = 90.0f * Smooth(u);
            y = Lerp(330.0f, lieY, EaseIn(u));
        } else if (t < kTap2) {
            const float u = (t - kTilt) / (kTap2 - kTilt), h = 4.0f * u * (1.0f - u);
            rotation = 90.0f - 8.0f * h;
            y = lieY - 46.0f * h;
        } else if (t < kLift0) {
            rotation = 90.0f;
            y = lieY;
        } else if (t < kLift1) {
            rotation = 90.0f;
            y = Lerp(lieY, kHoldY, Smooth((t - kLift0) / (kLift1 - kLift0)));
        } else {
            rotation = 90.0f + 3.0f * std::sin((t - kLift1) * 55.0f) * Clamp01((t - kLift1) / 0.1f);    // 割れる前に震える
            y = kHoldY;
        }
        Squash(t - kTilt, 0.12f, 0.08f, sx, sy);
        Squash(t - kTap2, 0.12f, 0.08f, sx, sy);
        if (t < kOpen) {
            out.push_back({ kEgg, x, y, kEggW * sx, kEggH * sy, rotation, alpha });
            const int crack = t >= kTap2 ? kCrack4 : (t >= kTilt ? kCrack2 : -1);
            if (crack >= 0) out.push_back({ static_cast<Image>(crack), x, y, kEggW * sx, kEggH * sy, rotation, alpha });
        } else {
            const float u = t - kOpen;
            OpenAndDrop(u, x, kHoldY, kEggW, kEggH, 640.0f, 400.0f, kTitleW * 0.62f, 640.0f, out);
            const float su = (u - kOpenLength) / 0.4f;
            if (su > 0.0f) out.push_back({ kSubtitle, 640.0f, 480.0f, kSubtitleW * 0.5f, kSubtitleH * 0.5f, 0.0f, Smooth(su) });
        }
        for (Item& item : out) item.alpha *= fade;
        // 打ち付けたときに飛ぶ殻のかけら
        for (float tap : { kTilt, kTap2 }) {
            const float d = t - tap;
            if (d < 0.0f || d >= 0.5f) continue;
            for (int i = 0; i < 5; ++i) {
                const float angle = (200.0f + i * 35.0f) * kPi / 180.0f, speed = 180.0f + i * 25.0f;
                out.push_back({ kChip, 640.0f + std::cos(angle) * speed * d * (i % 2 ? 1.0f : -1.0f) * 0.6f,
                    kFloor - 6.0f + (-speed * 0.9f * d + 600.0f * d * d), 7.0f, 7.0f, 0.0f, (1.0f - d / 0.5f) * fade });
            }
        }
    }

    float SplashCompleteLength() { return kSLift + kOpenLength; }

    void Splash(float t, float progress, float completeTime, std::vector<Item>& out) {
        out.clear();
        const float lieY = kSFloor - kSEggW * 0.5f;
        const float x = 320.0f;
        if (completeTime < 0.0f || t < completeTime) {
            // 準備中 : 横になった卵が、コン、コン、(休み) を繰り返す
            const float c = std::fmod(t, kKnockCycle);
            float y = lieY, rotation = 90.0f, sx = 1.0f, sy = 1.0f;
            const float hops[2][2] = { { 0.0f, 0.3f }, { 0.3f, 0.6f } };
            for (const auto& hop : hops) {
                if (c >= hop[0] && c < hop[1]) {
                    const float u = (c - hop[0]) / (hop[1] - hop[0]), h = 4.0f * u * (1.0f - u);
                    y = lieY - 14.0f * h;
                    rotation = 90.0f - 6.0f * h;
                }
            }
            for (float tap : { 0.3f, 0.6f }) Squash(c - tap, 0.08f, 0.07f, sx, sy);
            out.push_back({ kEgg, x, y, kSEggW * sx, kSEggH * sy, rotation, 1.0f });
            // ひび : 進み具合で 1〜5 段階
            const int stage = (std::min)(5, static_cast<int>(Clamp01(progress) * 5.0f));
            if (stage > 0) out.push_back({ static_cast<Image>(kCrack1 + stage - 1), x, y, kSEggW * sx, kSEggH * sy, rotation, 1.0f });
            // 打ち付けたときのかけら
            for (float tap : { 0.3f, 0.6f }) {
                const float d = c - tap;
                if (d < 0.0f || d >= 0.3f) continue;
                for (int i = 0; i < 3; ++i) {
                    const float side = i % 2 ? 1.0f : -1.0f;
                    out.push_back({ kChip, x + side * (20.0f + 60.0f * d) * (1.0f + i * 0.3f), kSFloor - 3.0f + (-90.0f * d + 400.0f * d * d) * (1.0f + i * 0.2f),
                        4.0f, 4.0f, 0.0f, 1.0f - d / 0.3f });
                }
            }
        } else {
            // 準備が終わった : 持ち上がって、パカッと開き、ロゴが落ちてくる
            const float u = t - completeTime;
            if (u < kSLift) {
                const float y = Lerp(lieY, kSHoldY, Smooth(u / kSLift));
                out.push_back({ kEgg, x, y, kSEggW, kSEggH, 90.0f, 1.0f });
                out.push_back({ kCrack5, x, y, kSEggW, kSEggH, 90.0f, 1.0f });
            } else {
                OpenAndDrop(u - kSLift, x, kSHoldY, kSEggW, kSEggH, 320.0f, 190.0f, kTitleW * 0.36f, 300.0f, out);
            }
        }
    }

} // namespace EggIntro
} // namespace EGGEngine
