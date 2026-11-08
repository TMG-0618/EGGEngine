#include "LogoIntro.hlsli"

// ============================================================
// ロゴ : 初めは限りなく黒に近い形だけが置いてある。粒子が集まってきた所 (arrival の時刻) から、
//        ざらついた光る面 → 磨かれたクローム (厚いガラスのような映り込み) に変わっていく
// ============================================================

Texture2D<float32_t4> gNormalMap : register(t1);             // 凹凸 (OpenGL 形式)
Texture2D<float32_t4> gMetallicRoughness : register(t2);     // G = 粗さ
SamplerState gSampler : register(s0);

struct MeshOutput
{
    float32_t4 position : SV_POSITION;
    float32_t3 world : TEXCOORD0;
    float32_t3 normal : TEXCOORD1;
    float32_t2 uv : TEXCOORD2;
    float arrival : TEXCOORD3;
};

float32_t3 PerturbNormal(float32_t3 n, float32_t3 world, float32_t2 uv, float32_t3 mapValue)
{
    // UV の向きから接線を求める (頂点に接線を持たせない)
    float32_t3 dp1 = ddx(world), dp2 = ddy(world);
    float32_t2 duv1 = ddx(uv), duv2 = ddy(uv);
    float32_t3 dp2perp = cross(dp2, n), dp1perp = cross(n, dp1);
    float32_t3 t = dp2perp * duv1.x + dp1perp * duv2.x;
    float32_t3 b = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = rsqrt(max(dot(t, t), dot(b, b)) + 1e-12f);
    t *= invmax; b *= invmax;
    float32_t3 m = mapValue * 2.0f - 1.0f;
    // OpenGL 形式 : 緑 = 上 (UV の v は下向きなので逆)
    return normalize(t * m.x - b * m.y + n * m.z);
}

float32_t4 main(MeshOutput input) : SV_TARGET0
{
    float32_t3 n = normalize(input.normal);
    float32_t3 v = normalize(gCameraPosition - input.world);
    if (dot(n, v) < -0.2f) n = -n;      // 両面 (裏が見えた所)
    float32_t3 mapN = gNormalMap.Sample(gSampler, input.uv).xyz;
    float roughMap = gMetallicRoughness.Sample(gSampler, input.uv).g;

    // ---- 粒子が集まった具合 ----
    float local = gTime - input.arrival;                 // この点に粒子が届いてからの秒数
    float formed = smoothstep(-0.05f, 0.55f, local);      // 0 = 黒い形 / 1 = クローム
    float front = exp(-pow((local - 0.04f) / 0.10f, 2.0f));   // 届いた瞬間の光る帯
    float polish = smoothstep(0.15f, 1.1f, local);       // 磨かれていく

    float32_t3 nDetail = PerturbNormal(n, input.world, input.uv, mapN);
    // 集まりたての所は細かい粒でざらつく
    float grain = Hash21(floor(input.uv * 900.0f)) * 2.0f - 1.0f;
    float32_t3 nGrain = normalize(nDetail + (1.0f - polish) * 0.35f * float32_t3(grain, Hash21(floor(input.uv * 900.0f) + 7.0f) * 2.0f - 1.0f, 0.0f));
    float32_t3 r = reflect(-v, nGrain);
    float ndv = saturate(dot(nGrain, v));

    float rough = lerp(0.65f, max(roughMap, 0.03f), polish);
    float32_t3 env = Studio(r, rough);
    // 銀のクローム (フレネル : 斜めほど映り込みが強い)
    float32_t3 f0 = float32_t3(0.62f, 0.63f, 0.66f);
    float32_t3 fresnel = f0 + (1.0f - f0) * pow(1.0f - ndv, 5.0f);
    float32_t3 chrome = env * fresnel;
    // 縁 (面取り) がくっきり光る : 厚いガラスの縁に光が回り込む感じ
    float rim = pow(1.0f - ndv, 3.0f);
    chrome += Studio(normalize(r + float32_t3(0.0f, 0.25f, 0.0f)), 0.3f) * rim * 0.25f;

    // まだ粒子が来ていない所 : ほとんど黒。縁だけかすかに見える
    float32_t3 dark = env * 0.020f + rim * 0.015f;

    float32_t3 color = lerp(dark, chrome, formed);
    // 届いた瞬間の光と、集まりたての細かいきらめき
    float glitter = step(0.985f, Hash21(floor(input.uv * 1400.0f) + floor(gTime * 24.0f)));
    color += float32_t3(0.85f, 0.92f, 1.0f) * (front * 1.1f + glitter * (1.0f - polish) * formed * 3.0f);
    color *= gIntensity * gFade;
    return float32_t4(color, 1.0f);
}
