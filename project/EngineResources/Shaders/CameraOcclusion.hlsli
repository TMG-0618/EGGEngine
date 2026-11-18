// ============================================================
// カメラの定数 (b2) と、カメラと追う相手の間の物を透かす・粒子にする処理
//   C++ の ConstBufferDataCamera / CameraOcclusionGpu (Camera.h) と同じ並び
//   CameraOcclusionClip をピクセルシェーダーの最初で呼ぶと、消える所は discard する
//     ・透かす (Cutout) : カメラ → 相手の線のまわり (相手に近いほど太い) を、細かい点の模様で抜く
//     ・粒子化 (Dissolve) : 箱の中の物を、画面に規則正しく並んだ粒にして、amount が大きいほど粒を小さくする
// ============================================================
#ifndef CAMERA_OCCLUSION_HLSLI
#define CAMERA_OCCLUSION_HLSLI

// 水たまり 1 つ (C++ の PuddleGpu と同じ並び。使い方は Weather.hlsli)
struct PuddleGpu
{
    float32_t4x4 worldToLocal;      // ワールド → 水たまりのローカル
    float32_t4 bounds;              // ローカルの XZ の範囲 (minX, minZ, maxX, maxZ)
    float32_t edgeSoftness;         // ふちのぼかし
    float32_t rimWidth;             // まわりの湿った輪の幅
    float32_t heightRange;          // 水たまりの面から上下これだけの面に貼る
    float32_t pointCount;           // 形の点の数
    float32_t3 up;                  // 水面の向き (ワールド)
    float32_t darkening;            // 水の下の色が暗くなる量
    float32_t4 waterColor;          // 水の色 (a = 濁り)
    float32_t ripples;              // 雨の波紋の強さ
    float32_t3 puddlePadding;
    float32_t4 points[16];          // 形 (ローカルの xz。1 つの float4 に 2 点)
};

static const uint32_t kMaxPuddles = 16;

struct Camera
{
    float32_t4x4 viewProjection;
    float32_t3 worldPosition;   // カメラ (視点) のワールド座標
    float32_t cameraPadding;
    float32_t3 occTarget;       // 追う相手 (見る所)
    uint32_t occFlags;          // 1 = 透かす、2 = 粒子化
    float32_t occCutoutRadius;
    float32_t occCutoutStrength;
    float32_t occDissolveCell;  // 粒の間隔 (1080p のときのピクセル)
    uint32_t occBoxCount;
    float32_t4x4 occBoxes[8];   // ワールド → 箱の中 (-1〜1)
    float32_t4 occAmounts[2];   // 箱ごとの消える量 (0〜1)
    float32_t occScreenHeight;  // 描いている画面の高さ (ピクセル)
    float32_t3 occPadding;
    // ---- 天気 (Rain コンポーネント。C++ の WeatherGpu と同じ並び。使い方は Weather.hlsli) ----
    float32_t wetWetness;           // 0〜1 : 濡れ具合 (0 なら濡れの処理をしない)
    float32_t wetRippleStrength;    // 波紋の強さ
    float32_t wetRippleDensity;     // 0〜1 : 波紋の出る割合 (雨の強さ)
    float32_t wetRippleSize;        // 波紋 1 つの大きさ (m)
    float32_t wetDarkening;         // 0〜1 : 濡れて暗くなる量
    float32_t wetTime;              // 秒 (波紋を動かす)
    float32_t2 wetPadding;
    float32_t4 wetReflectionColor;  // 今まで通りの描き方の物に映す色 (a = 強さ)
    // ---- 水たまり (Puddle コンポーネント。C++ の PuddleSetGpu と同じ並び) ----
    uint32_t puddleCount;
    uint32_t3 puddleCountPadding;
    PuddleGpu puddles[kMaxPuddles];
};

// 4x4 の点の並び (0〜1)。少しずつ点を抜いて、なめらかに消えたように見せる
float32_t CameraOcclusionBayer(float32_t2 pixel)
{
    const float32_t kBayer[16] = { 0.0f, 8.0f, 2.0f, 10.0f, 12.0f, 4.0f, 14.0f, 6.0f, 3.0f, 11.0f, 1.0f, 9.0f, 15.0f, 7.0f, 13.0f, 5.0f };
    uint32_t2 p = uint32_t2(pixel) & 3u;
    return (kBayer[p.y * 4u + p.x] + 0.5f) / 16.0f;
}

float32_t CameraOcclusionHash(float32_t3 cell)
{
    return frac(sin(dot(cell, float32_t3(12.9898f, 78.233f, 37.719f))) * 43758.5453f);
}

// ドットのライト : p を、size のマス (ワールドの格子) の、法線の向きの面の真ん中にする。size が 0 なら p のまま
//   マスの中のピクセルは全部同じ位置でライト・影を計算するので、明るさ・影の形がドットになる
float32_t3 VoxelLightPosition(float32_t size, float32_t3 p, float32_t3 normal)
{
    if (size <= 0.0f)
    {
        return p;
    }
    float32_t3 n = normalize(normal);
    float32_t3 inside = p - n * (size * 0.5f);                  // 面の少し内側 = そのマスの中
    float32_t3 center = (floor(inside / size) + 0.5f) * size;   // マスの真ん中
    // 面の真ん中 (法線が一番強い軸の向きに、マスの半分だけ出す)
    float32_t3 a = abs(n);
    float32_t3 axis = (a.x >= a.y && a.x >= a.z) ? float32_t3(sign(n.x), 0.0f, 0.0f)
                    : (a.y >= a.z) ? float32_t3(0.0f, sign(n.y), 0.0f) : float32_t3(0.0f, 0.0f, sign(n.z));
    return center + axis * (size * 0.5f);
}

void CameraOcclusionClip(Camera camera, float32_t3 worldPosition, float32_t4 svPosition)
{
    if (camera.occFlags == 0u)
    {
        return;
    }
    // ---- 透かす : カメラ → 相手の線のまわりで、相手より手前の物 ----
    if ((camera.occFlags & 1u) != 0u && camera.occCutoutStrength > 0.001f)
    {
        float32_t3 segment = camera.occTarget - camera.worldPosition;
        float32_t len = length(segment);
        if (len > 0.01f)
        {
            float32_t3 dir = segment / len;
            float32_t along = dot(worldPosition - camera.worldPosition, dir);
            const float32_t kMargin = 0.45f;     // 相手のすぐ手前 (相手自身・足元) は抜かない
            if (along > 0.0f && along < len - kMargin)
            {
                float32_t3 closest = camera.worldPosition + dir * along;
                float32_t distance = length(worldPosition - closest);
                float32_t radius = camera.occCutoutRadius * lerp(0.35f, 1.0f, saturate(along / len));
                // 真ん中ほど多く抜く (ふちはなめらかに)
                float32_t fade = saturate((radius - distance) / max(radius * 0.45f, 0.001f)) * camera.occCutoutStrength;
                if (fade > CameraOcclusionBayer(svPosition.xy))
                {
                    discard;
                }
            }
        }
    }
    // ---- 粒子化 : 箱の中を、ワールドの格子の粒にする ----
    if ((camera.occFlags & 2u) != 0u)
    {
        for (uint32_t i = 0u; i < camera.occBoxCount && i < 8u; ++i)
        {
            float32_t3 b = mul(float32_t4(worldPosition, 1.0f), camera.occBoxes[i]).xyz;
            if (any(abs(b) > 1.03f))
            {
                continue;
            }
            float32_t amount = camera.occAmounts[i >> 2u][i & 3u];
            if (amount <= 0.001f)
            {
                continue;
            }
            // 画面に並んだ、規則正しい丸い粒 (45 度回した格子)。amount が大きいほど粒が小さくなって消えていく
            //   粒の間隔は画面の高さに合わせる (どの解像度でも同じ見た目)
            float32_t cell = max(camera.occDissolveCell, 2.0f) * (camera.occScreenHeight / 1080.0f);
            float32_t2 p = svPosition.xy / max(cell, 1.0f);
            p = float32_t2(p.x + p.y, p.y - p.x) * 0.70710678f;     // 45 度
            float32_t2 inCell = frac(p) - 0.5f;
            float32_t radius = 0.62f * (1.0f - amount);              // 0.62 : 粒どうしがほぼ触れる大きさ
            if (length(inCell) > radius)
            {
                discard;
            }
        }
    }
}

#endif
