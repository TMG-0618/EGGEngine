// ============================================================
// 起動演出 (3D ロゴ) の共通部分 : 定数 / 乱数 / 暗いスタジオの照明
//   世界 : x = 右、y = 上、z = 奥 (カメラは -Z 側から +Z を見る)。1 単位 = 2D ロゴの 100px
// ============================================================

cbuffer IntroConstants : register(b0)
{
    row_major float32_t4x4 gViewProjection;   // 行ベクトル (mul(位置, 行列))
    float32_t3 gCameraPosition;
    float gTime;                    // 演出の経過秒数
    float32_t2 gScreenSize;         // 描画先のピクセル数
    float gFloorY;                  // 床の高さ
    float gMirror;                  // 1 = 床に映った姿を描く (y を床で折り返す)
    float gIntensity;               // 明るさの倍率 (映り込みは暗く)
    float gSweep;                   // ロゴを横切る光 (0 → 1)
    float gFade;                    // 全体の明るさ (始まりの暗さ)
    float gFocal;                   // 1 単位が、奥行き 1 の所で何ピクセルか (粒子の大きさ用)
};

static const float kPi = 3.14159265f;

float Hash11(float p)
{
    p = frac(p * 0.1031f);
    p *= p + 33.33f;
    p *= p + p;
    return frac(p);
}

float Hash21(float32_t2 p)
{
    float32_t3 p3 = frac(float32_t3(p.xyx) * 0.1031f);
    p3 += dot(p3, p3.yzx + 33.33f);
    return frac((p3.x + p3.y) * p3.z);
}

float ValueNoise(float32_t2 p)
{
    float32_t2 i = floor(p), f = frac(p);
    float32_t2 u = f * f * (3.0f - 2.0f * f);
    float a = Hash21(i), b = Hash21(i + float32_t2(1, 0)), c = Hash21(i + float32_t2(0, 1)), d = Hash21(i + float32_t2(1, 1));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

// 床で折り返す (映り込みを描くとき)
float32_t3 MirrorPosition(float32_t3 p)
{
    if (gMirror > 0.5f) p.y = 2.0f * gFloorY - p.y;
    return p;
}

float32_t3 MirrorNormal(float32_t3 n)
{
    if (gMirror > 0.5f) n.y = -n.y;
    return n;
}

// 方向 d を中心にした柔らかい光 (sharp が大きいほど小さく鋭い)
float Lobe(float32_t3 r, float32_t3 d, float sharp)
{
    return pow(saturate(dot(r, normalize(d))), sharp);
}

// 縦長の細い光 (x の位置 / 向き d の水平方向だけで絞り、縦は長く伸ばす)
float Strip(float32_t3 r, float32_t3 d, float sharp, float height)
{
    float32_t3 dn = normalize(d);
    float32_t2 rh = normalize(r.xz + 1e-5f), dh = normalize(dn.xz);
    float across = pow(saturate(dot(rh, dh)), sharp);
    float along = exp(-pow((r.y - dn.y) / height, 2.0f));
    return across * along * saturate(dot(r, dn) * 4.0f);
}

// 暗いスタジオ : 左上の大きな柔らかい光 + 左右の細い縦長の光 + 上からの光 + 床の照り返し。
//   rough : 0 = 鏡 (光の形がくっきり) 〜 1 = ぼやける
float32_t3 Studio(float32_t3 r, float rough)
{
    rough = saturate(rough);
    float s = lerp(1.0f, 0.06f, sqrt(rough));          // 光を鋭く / ぼかす
    float energy = lerp(1.0f, 0.35f, rough);           // ぼけた光は暗い
    float key = Lobe(r, float32_t3(-0.55f, 0.55f, -1.0f), 18.0f * s) * 3.2f;
    float wide = Lobe(r, float32_t3(-0.3f, 0.35f, -1.0f), 2.5f * s + 0.8f) * 0.12f;
    float left = Strip(r, float32_t3(-1.0f, 0.15f, -0.45f), 300.0f * s + 4.0f, 0.55f) * 7.0f;
    float right = Strip(r, float32_t3(1.0f, 0.0f, -0.6f), 420.0f * s + 4.0f, 0.45f) * 4.5f;
    float top = Lobe(r, float32_t3(0.1f, 1.0f, -0.15f), 30.0f * s) * 2.0f;
    float floorBounce = saturate(-r.y) * 0.06f;
    // ロゴを横切る光 (細く強い光が左から右へ)
    float sweepX = lerp(-1.6f, 1.6f, gSweep);
    float sweep = Strip(r, float32_t3(sweepX, 0.25f, -1.0f), 900.0f * s + 6.0f, 0.9f) * 12.0f * sin(saturate(gSweep) * kPi);
    float v = (key + wide + left + right + top + sweep) * energy + floorBounce + 0.004f;
    return float32_t3(v * 0.97f, v, v * 1.05f);
}

// ACES は PostProcess の仕上げで掛かる。ここで扱う色は HDR (明るさの割合)
