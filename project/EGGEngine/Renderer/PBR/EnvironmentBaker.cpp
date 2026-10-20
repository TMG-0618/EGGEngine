#include "EGGEngine/Renderer/PBR/EnvironmentBaker.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>

namespace EGGEngine::IBL {

    namespace {
        constexpr float kPi = 3.14159265358979f;

        float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
        float SmoothStep(float e0, float e1, float x) {
            const float t = Clamp01((x - e0) / (e1 - e0));
            return t * t * (3.0f - 2.0f * t);
        }
        void Normalize(float v[3]) {
            const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (l > 1e-8f) { v[0] /= l; v[1] /= l; v[2] /= l; }
        }

        // 正距円筒図法の UV → 向き
        void PanoramaUVToDirection(float u, float v, float out[3]) {
            const float phi = (u - 0.5f) * 2.0f * kPi;
            const float theta = v * kPi;
            const float s = std::sin(theta);
            out[0] = s * std::sin(phi);
            out[1] = std::cos(theta);
            out[2] = s * std::cos(phi);
        }

        // パノラマを半分ずつ縮めた画像の列 (遠く・ぼかしたサンプルを速く取るため)
        struct Pyramid {
            std::vector<FloatImage> levels;
            float texelSolidAngle0 = 1.0f;     // 一番細かい段の 1 ピクセルの立体角 (平均)

            void Build(const FloatImage& source) {
                levels.clear();
                levels.push_back(source);
                while (levels.back().width > 8 && levels.back().height > 4) {
                    const FloatImage& src = levels.back();
                    FloatImage dst;
                    dst.Resize((std::max)(src.width / 2, 1), (std::max)(src.height / 2, 1));
                    for (int y = 0; y < dst.height; ++y) {
                        for (int x = 0; x < dst.width; ++x) {
                            float* d = dst.At(x, y);
                            for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
                                const float* s = src.At((std::min)(x * 2 + dx, src.width - 1), (std::min)(y * 2 + dy, src.height - 1));
                                d[0] += s[0] * 0.25f; d[1] += s[1] * 0.25f; d[2] += s[2] * 0.25f;
                            }
                        }
                    }
                    levels.push_back(std::move(dst));
                }
                texelSolidAngle0 = 4.0f * kPi / (static_cast<float>(source.width) * static_cast<float>(source.height));
            }

            // 段 level を、横はくり返し・縦は端で止めてバイリニアで読む
            void SampleLevel(int level, float u, float v, float out[3]) const {
                const FloatImage& img = levels[static_cast<size_t>(level)];
                const float fx = u * img.width - 0.5f;
                const float fy = v * img.height - 0.5f;
                const int x0 = static_cast<int>(std::floor(fx));
                const int y0 = static_cast<int>(std::floor(fy));
                const float tx = fx - x0, ty = fy - y0;
                auto wrapX = [&](int x) { x %= img.width; return x < 0 ? x + img.width : x; };
                auto clampY = [&](int y) { return y < 0 ? 0 : (y >= img.height ? img.height - 1 : y); };
                const float* a = img.At(wrapX(x0), clampY(y0));
                const float* b = img.At(wrapX(x0 + 1), clampY(y0));
                const float* c = img.At(wrapX(x0), clampY(y0 + 1));
                const float* d = img.At(wrapX(x0 + 1), clampY(y0 + 1));
                for (int i = 0; i < 3; ++i) {
                    const float top = a[i] + (b[i] - a[i]) * tx;
                    const float bottom = c[i] + (d[i] - c[i]) * tx;
                    out[i] = top + (bottom - top) * ty;
                }
            }

            // 向き dir を、ぼかし具合 lod (0 = 一番細かい段) で読む。段の間はなめらかにつなぐ
            void Sample(const float dir[3], float lod, float out[3]) const {
                float u, v;
                DirectionToPanoramaUV(dir, u, v);
                const float maxLod = static_cast<float>(levels.size() - 1);
                lod = lod < 0.0f ? 0.0f : (lod > maxLod ? maxLod : lod);
                const int l0 = static_cast<int>(lod);
                const int l1 = (std::min)(l0 + 1, static_cast<int>(levels.size()) - 1);
                const float t = lod - l0;
                float a[3], b[3];
                SampleLevel(l0, u, v, a);
                if (t <= 0.001f || l1 == l0) { out[0] = a[0]; out[1] = a[1]; out[2] = a[2]; return; }
                SampleLevel(l1, u, v, b);
                for (int i = 0; i < 3; ++i) out[i] = a[i] + (b[i] - a[i]) * t;
            }
        };

        float RadicalInverse(uint32_t bits) {
            bits = (bits << 16u) | (bits >> 16u);
            bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
            bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
            bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
            bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
            return static_cast<float>(bits) * 2.3283064365386963e-10f;
        }

        // 粗さ alpha の GGX で選んだ、光が来る向き (接空間。法線 = +Z。視線 = 法線とみなす)
        struct PrefilterSample {
            float l[3];         // 光の向き (接空間)
            float weight;       // N・L
            float lod;          // パノラマのどの段を読むか
        };

        std::vector<PrefilterSample> MakePrefilterSamples(float roughness, int count, float texelSolidAngle0) {
            std::vector<PrefilterSample> samples;
            const float alpha = (std::max)(roughness * roughness, 1e-4f);
            const float a2 = alpha * alpha;
            for (int i = 0; i < count; ++i) {
                const float xi0 = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
                const float xi1 = RadicalInverse(static_cast<uint32_t>(i));
                const float phi = 2.0f * kPi * xi0;
                const float cosTheta = std::sqrt((1.0f - xi1) / (1.0f + (a2 - 1.0f) * xi1));
                const float sinTheta = std::sqrt((std::max)(0.0f, 1.0f - cosTheta * cosTheta));
                const float h[3] = { sinTheta * std::cos(phi), sinTheta * std::sin(phi), cosTheta };
                // L = 2 (V・H) H - V (V = N = +Z)
                PrefilterSample s{};
                s.l[0] = 2.0f * cosTheta * h[0];
                s.l[1] = 2.0f * cosTheta * h[1];
                s.l[2] = 2.0f * cosTheta * h[2] - 1.0f;
                s.weight = s.l[2];
                if (s.weight <= 0.0f) continue;
                // サンプルの立体角から、読むパノラマの段を決める (少ないサンプルでもチラつかないように)
                const float d = cosTheta * cosTheta * (a2 - 1.0f) + 1.0f;
                const float D = a2 / (kPi * d * d);
                const float pdf = D * 0.25f;   // D * NdotH / (4 VdotH)、V = N なので NdotH = VdotH
                const float saSample = 1.0f / (static_cast<float>(count) * pdf + 1e-6f);
                s.lod = 0.5f * std::log2(saSample / texelSolidAngle0) + 1.0f;
                samples.push_back(s);
            }
            return samples;
        }

        // SH (球面調和関数) の基底 9 個 (l ≦ 2)
        void SHBasis(const float d[3], float y[9]) {
            const float x = d[0], yy = d[1], z = d[2];
            y[0] = 0.282095f;
            y[1] = 0.488603f * yy;
            y[2] = 0.488603f * z;
            y[3] = 0.488603f * x;
            y[4] = 1.092548f * x * yy;
            y[5] = 1.092548f * yy * z;
            y[6] = 0.315392f * (3.0f * z * z - 1.0f);
            y[7] = 1.092548f * x * z;
            y[8] = 0.546274f * (x * x - yy * yy);
        }

        // 行を、何本かのスレッドで分けて処理する
        template <class Fn>
        void ParallelRows(int rowCount, int threads, Fn&& fn) {
            std::atomic<int> next{ 0 };
            auto worker = [&]() {
                for (int row = next.fetch_add(1); row < rowCount; row = next.fetch_add(1)) fn(row);
            };
            std::vector<std::thread> pool;
            for (int i = 1; i < threads; ++i) pool.emplace_back(worker);
            worker();
            for (auto& t : pool) t.join();
        }
    } // namespace

    // ============================================================
    // 小物
    // ============================================================
    void CubeTexelDirection(int face, int x, int y, int size, float out[3]) {
        const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size) * 2.0f - 1.0f;   // 右へ +
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size) * 2.0f - 1.0f;   // 下へ +
        switch (face) {
        case 0: out[0] = 1.0f;  out[1] = -v;    out[2] = -u;    break;    // +X
        case 1: out[0] = -1.0f; out[1] = -v;    out[2] = u;     break;    // -X
        case 2: out[0] = u;     out[1] = 1.0f;  out[2] = v;     break;    // +Y
        case 3: out[0] = u;     out[1] = -1.0f; out[2] = -v;    break;    // -Y
        case 4: out[0] = u;     out[1] = -v;    out[2] = 1.0f;  break;    // +Z
        default: out[0] = -u;   out[1] = -v;    out[2] = -1.0f; break;    // -Z
        }
        Normalize(out);
    }

    void DirectionToPanoramaUV(const float dir[3], float& u, float& v) {
        u = 0.5f + std::atan2(dir[0], dir[2]) / (2.0f * kPi);
        const float y = dir[1] < -1.0f ? -1.0f : (dir[1] > 1.0f ? 1.0f : dir[1]);
        v = std::acos(y) / kPi;
    }

    uint16_t FloatToHalf(float value) {
        if (!(value > 0.0f)) return 0;              // 負・NaN は 0 (光の量なので)
        if (value > 65504.0f) value = 65504.0f;
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        const int32_t exponent = static_cast<int32_t>((bits >> 23) & 0xFF) - 127 + 15;
        uint32_t mantissa = bits & 0x7FFFFF;
        if (exponent <= 0) {
            // 非正規化数 (とても小さい値)
            if (exponent < -10) return 0;
            mantissa |= 0x800000;
            const int shift = 14 - exponent;
            uint32_t half = mantissa >> shift;
            if ((mantissa >> (shift - 1)) & 1) ++half;     // 四捨五入
            return static_cast<uint16_t>(half);
        }
        uint32_t half = (static_cast<uint32_t>(exponent) << 10) | (mantissa >> 13);
        if (mantissa & 0x1000) ++half;                     // 四捨五入 (繰り上がりで指数が増えても正しい)
        if (half >= 0x7C00) half = 0x7BFF;
        return static_cast<uint16_t>(half);
    }

    float HalfToFloat(uint16_t value) {
        const uint32_t exponent = (value >> 10) & 0x1F;
        const uint32_t mantissa = value & 0x3FF;
        float result;
        if (exponent == 0) result = std::ldexp(static_cast<float>(mantissa), -24);
        else if (exponent == 31) result = 65504.0f;
        else result = std::ldexp(static_cast<float>(mantissa | 0x400), static_cast<int>(exponent) - 25);
        return (value & 0x8000) ? -result : result;
    }

    // ============================================================
    // 手続き生成の空
    // ============================================================
    FloatImage RenderProceduralSky(const ProceduralSky& sky, int width, int height) {
        FloatImage image;
        image.Resize(width, height);
        float sun[3] = { sky.sunDirection[0], sky.sunDirection[1], sky.sunDirection[2] };
        Normalize(sun);
        const float radius = sky.sunSize * kPi / 180.0f;
        const float diskOuter = std::cos(radius * 1.25f);
        const float diskInner = std::cos(radius * 0.8f);
        const float haloScale = sky.sunIntensity / 20.0f;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                float d[3];
                PanoramaUVToDirection((x + 0.5f) / width, (y + 0.5f) / height, d);
                float* c = image.At(x, y);
                if (d[1] >= 0.0f) {
                    // 空 : 真上の色 → 地平線の色 (地平線の近くが広く明るい)
                    const float t = std::pow(1.0f - d[1], 2.5f);
                    for (int i = 0; i < 3; ++i) c[i] = sky.zenith[i] + (sky.horizon[i] - sky.zenith[i]) * t;
                } else {
                    // 地面 : 地平線からすぐに地面の色へ
                    const float t = 1.0f - std::pow(1.0f + d[1], 8.0f);
                    for (int i = 0; i < 3; ++i) c[i] = sky.horizon[i] + (sky.ground[i] - sky.horizon[i]) * t;
                }
                if (sky.sun) {
                    const float cosA = d[0] * sun[0] + d[1] * sun[1] + d[2] * sun[2];
                    const float above = SmoothStep(-0.02f, 0.01f, d[1]);    // 地平線より下には出さない
                    const float disk = SmoothStep(diskOuter, diskInner, cosA) * sky.sunIntensity;
                    const float cosPositive = cosA > 0.0f ? cosA : 0.0f;
                    const float halo = (std::pow(cosPositive, 400.0f) * 0.6f + std::pow(cosPositive, 12.0f) * 0.06f) * haloScale;
                    for (int i = 0; i < 3; ++i) c[i] += sky.sunColor[i] * (disk + halo) * above;
                }
            }
        }
        return image;
    }

    void ShrinkToWidth(FloatImage& image, int maxWidth) {
        while (image.width > maxWidth && image.height > 1) {
            FloatImage dst;
            dst.Resize(image.width / 2, (std::max)(image.height / 2, 1));
            for (int y = 0; y < dst.height; ++y) {
                for (int x = 0; x < dst.width; ++x) {
                    float* d = dst.At(x, y);
                    for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
                        const float* s = image.At((std::min)(x * 2 + dx, image.width - 1), (std::min)(y * 2 + dy, image.height - 1));
                        d[0] += s[0] * 0.25f; d[1] += s[1] * 0.25f; d[2] += s[2] * 0.25f;
                    }
                }
            }
            image = std::move(dst);
        }
    }

    // ============================================================
    // 焼く
    // ============================================================
    BakeResult Bake(const FloatImage& panorama, int baseSize, int mipCount, const std::atomic<bool>* cancel, int threads) {
        BakeResult result;
        if (panorama.Empty()) return result;
        if (threads <= 0) threads = (std::max)(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
        baseSize = (std::max)(baseSize, 4);
        int maxMips = 1;
        for (int s = baseSize; s > 4; s /= 2) ++maxMips;    // 一番小さい段が 4 ピクセル以上
        mipCount = (std::clamp)(mipCount, 1, maxMips);
        auto cancelled = [&]() { return cancel && cancel->load(); };

        Pyramid pyramid;
        pyramid.Build(panorama);

        // ---- 拡散光 (SH) : 小さい段で全方向を足し合わせる ----
        {
            size_t level = 0;
            while (level + 1 < pyramid.levels.size() && pyramid.levels[level].width > 128) ++level;
            const FloatImage& img = pyramid.levels[level];
            double sh[9][3] = {};
            for (int y = 0; y < img.height; ++y) {
                const float v = (y + 0.5f) / img.height;
                const float theta = v * kPi;
                const float dOmega = (2.0f * kPi / img.width) * (kPi / img.height) * std::sin(theta);
                for (int x = 0; x < img.width; ++x) {
                    float d[3];
                    PanoramaUVToDirection((x + 0.5f) / img.width, v, d);
                    float basis[9];
                    SHBasis(d, basis);
                    const float* c = img.At(x, y);
                    for (int k = 0; k < 9; ++k) for (int i = 0; i < 3; ++i) sh[k][i] += c[i] * basis[k] * dOmega;
                }
            }
            // 余弦 (ランバート) で畳み込み、π で割る : 帯ごとに 1, 2/3, 1/4 倍
            const float band[9] = { 1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
            for (int k = 0; k < 9; ++k) for (int i = 0; i < 3; ++i) result.sh[k][i] = static_cast<float>(sh[k][i]) * band[k];
        }

        // ---- 映り込み (キューブマップ) ----
        result.levels.resize(static_cast<size_t>(mipCount));
        for (int mip = 0; mip < mipCount; ++mip) {
            if (cancelled()) { result.cancelled = true; return result; }
            const int size = (std::max)(baseSize >> mip, 1);
            BakeResult::Level& level = result.levels[static_cast<size_t>(mip)];
            level.size = size;
            level.rgbaHalf.assign(static_cast<size_t>(size) * static_cast<size_t>(size) * 4 * 6, 0);

            const float roughness = mipCount > 1 ? static_cast<float>(mip) / static_cast<float>(mipCount - 1) : 0.0f;
            const int sampleCount = mip == 0 ? 1 : (mip == 1 ? 64 : 128);
            const std::vector<PrefilterSample> samples = mip == 0
                ? std::vector<PrefilterSample>{} : MakePrefilterSamples(roughness, sampleCount, pyramid.texelSolidAngle0);
            // 粗さ 0 の段 : そのまま写す (キューブの 1 テクセルの大きさに合わせて、パノラマを少しだけぼかして読む)
            const float cubeTexelSolidAngle = 4.0f * kPi / (6.0f * static_cast<float>(size) * static_cast<float>(size));
            const float directLod = (std::max)(0.0f, 0.5f * std::log2(cubeTexelSolidAngle / pyramid.texelSolidAngle0));

            ParallelRows(size * 6, threads, [&](int row) {
                if (cancelled()) return;
                const int face = row / size;
                const int y = row % size;
                uint16_t* out = level.rgbaHalf.data() + (static_cast<size_t>(face) * size * size + static_cast<size_t>(y) * size) * 4;
                for (int x = 0; x < size; ++x, out += 4) {
                    float n[3];
                    CubeTexelDirection(face, x, y, size, n);
                    float color[3] = { 0.0f, 0.0f, 0.0f };
                    if (samples.empty()) {
                        pyramid.Sample(n, directLod, color);
                    } else {
                        // 法線のまわりの座標軸
                        const float up[3] = { std::fabs(n[2]) < 0.999f ? 0.0f : 1.0f, 0.0f, std::fabs(n[2]) < 0.999f ? 1.0f : 0.0f };
                        float t[3] = { up[1] * n[2] - up[2] * n[1], up[2] * n[0] - up[0] * n[2], up[0] * n[1] - up[1] * n[0] };
                        Normalize(t);
                        const float b[3] = { n[1] * t[2] - n[2] * t[1], n[2] * t[0] - n[0] * t[2], n[0] * t[1] - n[1] * t[0] };
                        float total = 0.0f;
                        for (const PrefilterSample& s : samples) {
                            const float l[3] = {
                                t[0] * s.l[0] + b[0] * s.l[1] + n[0] * s.l[2],
                                t[1] * s.l[0] + b[1] * s.l[1] + n[1] * s.l[2],
                                t[2] * s.l[0] + b[2] * s.l[1] + n[2] * s.l[2] };
                            float c[3];
                            pyramid.Sample(l, s.lod, c);
                            color[0] += c[0] * s.weight; color[1] += c[1] * s.weight; color[2] += c[2] * s.weight;
                            total += s.weight;
                        }
                        if (total > 0.0f) { color[0] /= total; color[1] /= total; color[2] /= total; }
                    }
                    out[0] = FloatToHalf(color[0]);
                    out[1] = FloatToHalf(color[1]);
                    out[2] = FloatToHalf(color[2]);
                    out[3] = FloatToHalf(1.0f);
                }
            });
        }
        if (cancelled()) result.cancelled = true;
        return result;
    }

} // namespace EGGEngine::IBL
