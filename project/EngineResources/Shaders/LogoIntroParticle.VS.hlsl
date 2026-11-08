#include "LogoIntro.hlsli"

// ============================================================
// 粒子 : 画面の外 (主に右) から渦を巻きながら飛んできて、ロゴの表面の決まった点 (target) に arrival の時刻に届く。
//   kind 0 : 届いたら一瞬光って表面に溶け込む
//   kind 2 : 届いたら跳ね返って、細かいちりになって風に流されながら落ちていく
//   kind 1 : 部屋に漂うちり (ずっといる)
//   1 粒 = 四角 1 枚。動いている向きに少し伸ばす (速い粒は線のように見える)
// ============================================================

struct Particle
{
    float32_t3 target;
    float arrival;
    float32_t3 start;
    float flight;           // 飛んでいる秒数 (kind 1 : 漂う速さ)
    float32_t3 normal;
    float seed;
    float kind;
    float size;
    float bright;
    float pad;
};
StructuredBuffer<Particle> gParticles : register(t0);

struct ParticleOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 corner : TEXCOORD0;
    float32_t3 color : TEXCOORD1;
};

// t 秒のときの位置。visible = 見える割合 / bright = 明るさ
float32_t3 Evaluate(Particle p, float t, out float visible, out float bright)
{
    float h1 = Hash11(p.seed * 911.0f), h2 = Hash11(p.seed * 577.0f + 3.0f), h3 = Hash11(p.seed * 313.0f + 7.0f);
    visible = 0.0f;
    bright = p.bright;
    if (p.kind > 0.5f && p.kind < 1.5f) {
        // 漂うちり
        float32_t3 drift = float32_t3(0.9f, -0.12f, 0.15f) * p.flight * t;
        float32_t3 wobble = float32_t3(sin(t * 0.7f + p.seed * 40.0f), sin(t * 0.9f + p.seed * 23.0f), cos(t * 0.6f + p.seed * 17.0f)) * 0.15f;
        visible = smoothstep(0.0f, 1.5f, t) * (0.55f + 0.45f * sin(t * (2.0f + h1 * 3.0f) + p.seed * 60.0f));
        bright *= 0.5f;
        return p.start + drift + wobble;
    }
    float launch = p.arrival - p.flight;
    float s = (t - launch) / p.flight;
    if (s < 0.0f) return p.start;
    if (s <= 1.0f) {
        // 飛んでくる : 近づくほどゆっくり (ふわっと止まる)。遠いほど大きく渦を巻く
        float e = 1.0f - pow(1.0f - s, 2.4f);
        float amp = (0.5f + h1 * 1.6f) * pow(1.0f - e, 1.2f);
        float32_t3 curl = float32_t3(sin(p.seed * 40.0f + s * (5.0f + h2 * 4.0f)),
                                     cos(p.seed * 23.0f + s * (4.0f + h3 * 3.0f)),
                                     sin(p.seed * 17.0f + s * 6.0f)) * amp;
        visible = smoothstep(0.0f, 0.15f, s);
        bright *= 0.45f + 1.2f * e * e;
        return lerp(p.start, p.target, e) + curl;
    }
    float tau = t - p.arrival;
    if (p.kind < 0.5f) {
        // 溶け込む : 一瞬強く光って消える
        visible = saturate(1.0f - tau / 0.12f);
        bright *= 1.0f + 5.0f * exp(-tau * 40.0f);
        return p.target;
    }
    // 跳ね返ってちりになる
    float life = 1.0f + h1 * 2.2f;
    if (tau > life) return p.target;
    float32_t3 v0 = p.normal * (0.25f + 0.7f * h2) + float32_t3((h3 - 0.35f) * 0.9f, 0.15f + h1 * 0.5f, 0.0f);
    float32_t3 wind = float32_t3(1.0f, 0.15f, 0.2f) * pow(tau, 1.6f) * (0.25f + 0.5f * h3);
    visible = pow(saturate(1.0f - tau / life), 1.5f);
    bright *= 0.55f + 2.0f * exp(-tau * 25.0f);
    return p.target + v0 * (tau / (1.0f + tau)) + float32_t3(0.0f, -0.22f, 0.0f) * tau * tau + wind;
}

ParticleOutput main(uint32_t vertexId : SV_VertexID, uint32_t instanceId : SV_InstanceID)
{
    static const float32_t2 kCorners[6] = { float32_t2(-1, -1), float32_t2(-1, 1), float32_t2(1, 1), float32_t2(-1, -1), float32_t2(1, 1), float32_t2(1, -1) };
    ParticleOutput output;
    output.corner = kCorners[vertexId];
    output.color = float32_t3(0.0f, 0.0f, 0.0f);
    output.position = float32_t4(0.0f, 0.0f, -1.0f, 1.0f);      // 見えない粒は画面の外へ

    Particle p = gParticles[instanceId];
    float visible, bright, visiblePrev, brightPrev;
    float32_t3 pos = MirrorPosition(Evaluate(p, gTime, visible, bright));
    float32_t3 prev = MirrorPosition(Evaluate(p, gTime - 0.025f, visiblePrev, brightPrev));
    if (visible <= 0.002f) return output;

    float32_t4 c0 = mul(float32_t4(pos, 1.0f), gViewProjection);
    float32_t4 c1 = mul(float32_t4(prev, 1.0f), gViewProjection);
    if (c0.w <= 0.05f || c1.w <= 0.05f) return output;
    float32_t2 halfSize = gScreenSize * 0.5f;
    float32_t2 s0 = c0.xy / c0.w * halfSize, s1 = c1.xy / c1.w * halfSize;      // ピクセル (中心が 0)
    // 大きさ : 奥行きで小さくなる (最低 1 ピクセル弱)
    float sizePx = max(0.010f * p.size * gFocal / c0.w, 0.9f);
    float32_t2 delta = s0 - s1;
    float len = length(delta);
    float32_t2 axis = len > 1e-3f ? delta / len : float32_t2(1.0f, 0.0f);
    float32_t2 perp = float32_t2(-axis.y, axis.x);
    float along = sizePx + len * 0.5f;
    float32_t2 center = len > 1e-3f ? (s0 + s1) * 0.5f : s0;
    float32_t2 offset = axis * output.corner.x * along + perp * output.corner.y * sizePx;
    float32_t2 ndc = (center + offset) / halfSize;
    output.position = float32_t4(ndc * c0.w, c0.z, c0.w);
    // 伸ばした分だけ暗く (光の量は同じ)
    float energy = sizePx / along;
    output.color = float32_t3(0.82f, 0.9f, 1.0f) * bright * visible * energy * gIntensity * gFade * 0.35f;
    return output;
}
