// ============================================================
// ポストエフェクトグラフ (PostEffect コンポーネント) の共通
//   MaterialGraph::Generate (Domain::PostEffect) が作るピクセルシェーダーが #include する
//   C++ の ScreenEffects::Constants と 1:1
//
//   t0 : 今の画面 (前の PostEffect まで掛かった物。sRGB の画像をリニアで読む)
//   t1 : 奥行き (深度バッファ。0 = 手前〜1 = 奥)
//   t2 : マスク (Object の PostEffect : 付けたオブジェクトが映っている所 = 1)
//   t3〜t6 : 画像ノード
// ============================================================

struct PostEffectVSOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 uv : TEXCOORD0;
};

struct PostEffectFrame
{
    float32_t4 size;        // xy = 1 ピクセル (UV)、zw = ピクセル数
    float32_t4 time;        // x = 秒、y = sin(秒)、z = カメラの nearZ、w = farZ
    float32_t4 info;        // x = 強さ (intensity)、y = マスクあり (1) / 画面全体 (0)、z = 横 / 縦、w = 乱数用のフレーム番号
    float32_t4 params;      // paramA〜paramD
};

struct PostEffectConstants
{
    PostEffectFrame frame;
    float32_t4 v[256];      // グラフの値 (値ノード・色・つないでいない入力)
};

ConstantBuffer<PostEffectConstants> gPost : register(b0);
Texture2D<float32_t4> gSource : register(t0);
Texture2D<float32_t> gDepth : register(t1);
Texture2D<float32_t> gMask : register(t2);
Texture2D<float32_t4> gImage0 : register(t3);
Texture2D<float32_t4> gImage1 : register(t4);
Texture2D<float32_t4> gImage2 : register(t5);
Texture2D<float32_t4> gImage3 : register(t6);
SamplerState gLinearClamp : register(s0);
SamplerState gLinearWrap : register(s1);
SamplerState gPointClamp : register(s2);

static const float32_t kPostPi = 3.14159265f;

// ---- 基本 ----
float32_t PostLuminance(float32_t3 c)
{
    return dot(c, float32_t3(0.2126f, 0.7152f, 0.0722f));
}

float32_t3 PostScreen(float32_t2 uv)
{
    return gSource.SampleLevel(gLinearClamp, uv, 0.0f).rgb;
}

float32_t PostMask(float32_t2 uv)
{
    if (gPost.frame.info.y < 0.5f) return 1.0f;
    return gMask.SampleLevel(gLinearClamp, uv, 0.0f);
}

// 奥行き (0〜1)。深度バッファは画面より大きいことがあるので、UV ではなくピクセルで読む
float32_t PostRawDepth(float32_t2 uv)
{
    int32_t2 p = int32_t2(saturate(uv) * (gPost.frame.size.zw - 1.0f) + 0.5f);
    return gDepth.Load(int32_t3(p, 0));
}

// カメラからの距離 (ビュー空間の z)
float32_t PostViewDistance(float32_t2 uv)
{
    float32_t d = PostRawDepth(uv);
    float32_t n = gPost.frame.time.z;
    float32_t f = gPost.frame.time.w;
    return n * f / max(f - d * (f - n), 1e-5f);
}

// ---- 乱数・ノイズ ----
float32_t PostHash(float32_t3 p)
{
    p = frac(p * 0.1031f);
    p += dot(p, p.zyx + 31.32f);
    return frac((p.x + p.y) * p.z);
}

float32_t PostRandom(float32_t2 uv, float32_t seed, float32_t animate)
{
    float32_t2 pixel = floor(uv * gPost.frame.size.zw);
    float32_t t = animate > 0.5f ? gPost.frame.info.w : 0.0f;
    return PostHash(float32_t3(pixel, seed * 17.0f + t * 1.37f));
}

float32_t PostHash2(float32_t2 p)
{
    p = frac(p * float32_t2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float32_t PostNoise(float32_t2 p)
{
    float32_t2 i = floor(p);
    float32_t2 f = frac(p);
    float32_t a = PostHash2(i);
    float32_t b = PostHash2(i + float32_t2(1.0f, 0.0f));
    float32_t c = PostHash2(i + float32_t2(0.0f, 1.0f));
    float32_t d = PostHash2(i + float32_t2(1.0f, 1.0f));
    float32_t2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

// 何段か重ねたノイズ (0〜1)。ディゾルブの模様
float32_t PostFbm(float32_t2 p)
{
    float32_t sum = 0.0f;
    float32_t amp = 0.5f;
    [unroll] for (int32_t i = 0; i < 4; ++i)
    {
        sum += PostNoise(p) * amp;
        p = p * 2.03f + 17.0f;
        amp *= 0.5f;
    }
    return saturate(sum / 0.9375f);
}

// ---- 色 ----
float32_t3 PostGrayscale(float32_t3 c, float32_t k)
{
    return lerp(c, PostLuminance(c).xxx, saturate(k));
}

float32_t3 PostSepia(float32_t3 c, float32_t k)
{
    float32_t3 s = float32_t3(dot(c, float32_t3(0.393f, 0.769f, 0.189f)),
                              dot(c, float32_t3(0.349f, 0.686f, 0.168f)),
                              dot(c, float32_t3(0.272f, 0.534f, 0.131f)));
    return lerp(c, saturate(s), saturate(k));
}

// 0 (真ん中)〜k (隅)
float32_t PostVignette(float32_t2 uv, float32_t k, float32_t radius, float32_t smoothness)
{
    float32_t2 aspect = float32_t2(gPost.frame.info.z, 1.0f);
    float32_t d = length((uv - 0.5f) * 2.0f * aspect) / length(aspect);
    return smoothstep(radius, radius + max(smoothness, 0.001f), d) * saturate(k);
}

// ---- ぼかし ----
float32_t3 PostBoxBlur(float32_t2 uv, float32_t radius, float32_t spacing)
{
    int32_t r = (int32_t) clamp(round(radius), 0.0f, 8.0f);
    float32_t2 step = gPost.frame.size.xy * max(spacing, 0.0f);
    float32_t3 sum = 0.0f;
    [loop] for (int32_t y = -r; y <= r; ++y)
    {
        [loop] for (int32_t x = -r; x <= r; ++x)
        {
            sum += PostScreen(uv + float32_t2(x, y) * step);
        }
    }
    float32_t count = (2.0f * r + 1.0f) * (2.0f * r + 1.0f);
    return sum / count;
}

float32_t3 PostGaussianBlur(float32_t2 uv, float32_t sigma)
{
    sigma = max(sigma, 0.01f);
    // 2.5σ まで読む。読む数は片側 6 まで (広いときは間を空ける)
    float32_t reach = sigma * 2.5f;
    int32_t r = (int32_t) min(ceil(reach), 6.0f);
    float32_t spacing = max(reach / max((float32_t) r, 1.0f), 1.0f);
    float32_t3 sum = 0.0f;
    float32_t total = 0.0f;
    [loop] for (int32_t y = -r; y <= r; ++y)
    {
        [loop] for (int32_t x = -r; x <= r; ++x)
        {
            float32_t2 o = float32_t2(x, y) * spacing;
            float32_t w = exp(-dot(o, o) / (2.0f * sigma * sigma));
            sum += PostScreen(uv + o * gPost.frame.size.xy) * w;
            total += w;
        }
    }
    return sum / max(total, 1e-5f);
}

float32_t3 PostRadialBlur(float32_t2 uv, float32_t2 center, float32_t strength, float32_t samples)
{
    int32_t n = (int32_t) clamp(round(samples), 1.0f, 32.0f);
    float32_t2 dir = (center - uv) * strength;
    float32_t3 sum = 0.0f;
    [loop] for (int32_t i = 0; i < n; ++i)
    {
        float32_t t = (float32_t) i / (float32_t) n;
        sum += PostScreen(uv + dir * t);
    }
    return sum / (float32_t) n;
}

// ---- 輪郭 ----
// 奥行きの逆数の 2 階微分 (平らな面は 0 になる) を、奥行きに対する割合にする
float32_t PostDepthEdge(float32_t2 uv, float32_t width, float32_t threshold)
{
    float32_t2 o = gPost.frame.size.xy * max(width, 0.5f);
    float32_t z = PostViewDistance(uv);
    float32_t c = 1.0f / z;
    float32_t l = 1.0f / PostViewDistance(uv - float32_t2(o.x, 0.0f));
    float32_t r = 1.0f / PostViewDistance(uv + float32_t2(o.x, 0.0f));
    float32_t u = 1.0f / PostViewDistance(uv - float32_t2(0.0f, o.y));
    float32_t d = 1.0f / PostViewDistance(uv + float32_t2(0.0f, o.y));
    float32_t lap = (abs(l + r - 2.0f * c) + abs(u + d - 2.0f * c)) * z;
    float32_t t = max(threshold, 0.0001f);
    return smoothstep(t, t * 1.5f, lap);
}

float32_t PostColorEdge(float32_t2 uv, float32_t width, float32_t threshold)
{
    float32_t2 o = gPost.frame.size.xy * max(width, 0.5f);
    float32_t tl = PostLuminance(PostScreen(uv + float32_t2(-o.x, -o.y)));
    float32_t t = PostLuminance(PostScreen(uv + float32_t2(0.0f, -o.y)));
    float32_t tr = PostLuminance(PostScreen(uv + float32_t2(o.x, -o.y)));
    float32_t l = PostLuminance(PostScreen(uv + float32_t2(-o.x, 0.0f)));
    float32_t r = PostLuminance(PostScreen(uv + float32_t2(o.x, 0.0f)));
    float32_t bl = PostLuminance(PostScreen(uv + float32_t2(-o.x, o.y)));
    float32_t b = PostLuminance(PostScreen(uv + float32_t2(0.0f, o.y)));
    float32_t br = PostLuminance(PostScreen(uv + float32_t2(o.x, o.y)));
    float32_t gx = (tr + 2.0f * r + br) - (tl + 2.0f * l + bl);
    float32_t gy = (bl + 2.0f * b + br) - (tl + 2.0f * t + tr);
    float32_t th = max(threshold, 0.0001f);
    return smoothstep(th, th * 1.5f, sqrt(gx * gx + gy * gy));
}

// x = 外側 (オブジェクトの外に沿った帯)、y = 内側 (オブジェクトの中のふち)
float32_t2 PostMaskEdge(float32_t2 uv, float32_t width)
{
    if (gPost.frame.info.y < 0.5f) return float32_t2(0.0f, 0.0f);
    float32_t center = gMask.SampleLevel(gLinearClamp, uv, 0.0f);
    float32_t w = max(width, 0.5f);
    float32_t maxV = center;
    float32_t minV = center;
    [unroll] for (int32_t i = 0; i < 16; ++i)
    {
        float32_t a = (float32_t) i / 16.0f * 2.0f * kPostPi;
        float32_t2 dir = float32_t2(cos(a), sin(a)) * gPost.frame.size.xy;
        float32_t m1 = gMask.SampleLevel(gLinearClamp, uv + dir * w, 0.0f);
        float32_t m2 = gMask.SampleLevel(gLinearClamp, uv + dir * w * 0.5f, 0.0f);
        maxV = max(maxV, max(m1, m2));
        minV = min(minV, min(m1, m2));
    }
    return float32_t2(maxV * (1.0f - center), center * (1.0f - minV));
}

// ---- そのほか ----
// x = 消えた所 (1)、y = 消える境目の帯
float32_t2 PostDissolve(float32_t pattern, float32_t progress, float32_t edge)
{
    float32_t gone = pattern < progress ? 1.0f : 0.0f;
    float32_t band = (1.0f - gone) * (1.0f - smoothstep(progress, progress + max(edge, 0.0001f), pattern));
    band *= progress > 0.0001f ? 1.0f : 0.0f;
    return float32_t2(gone, band);
}

float32_t2 PostPixelate(float32_t2 uv, float32_t size)
{
    float32_t2 block = max(size, 1.0f) * gPost.frame.size.xy;
    return (floor(uv / block) + 0.5f) * block;
}

float32_t3 PostChromatic(float32_t2 uv, float32_t strength)
{
    float32_t2 offset = (uv - 0.5f) * 2.0f * strength * gPost.frame.size.xy;
    float32_t r = PostScreen(uv + offset).r;
    float32_t g = PostScreen(uv).g;
    float32_t b = PostScreen(uv - offset).b;
    return float32_t3(r, g, b);
}
