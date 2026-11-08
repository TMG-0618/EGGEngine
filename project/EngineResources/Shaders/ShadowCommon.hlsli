// ============================================================
// 平行光源の影 (シャドウマップ) を読む
//   C++ の ShadowMap::Constants と 1:1
// ============================================================

struct ShadowConstants
{
    float32_t4x4 lightViewProjection;   // ワールド → 光から見た画面 (正射影)
    float32_t texelSize;                // シャドウマップの 1 ピクセル (UV)
    float32_t depthBias;                // 奥行きのずらし
    float32_t normalBias;               // 面の向きへのずらし (ワールドの長さ)
    float32_t strength;                 // 影の濃さ
    float32_t softness;                 // ふちのぼかし (ピクセル数)
    int32_t enabled;                    // 0 なら影なし
    float32_t radius;                   // 影を出す範囲 (中心からの半径)
    float32_t padding;
    float32_t3 center;                  // 影を出す範囲の中心 (ここから離れると影が薄れて消える)
    float32_t padding2;
};

// 光がどれだけ届くか (1 = 届く、0 = 影)。N : 面の法線、L : 面から光への向き
float SampleShadow(ShadowConstants s, Texture2D<float> shadowMap, SamplerComparisonState shadowSampler,
    float32_t3 worldPosition, float32_t3 N, float32_t3 L)
{
    if (s.enabled == 0)
    {
        return 1.0f;
    }
    // 光に対して斜めの面ほど大きくずらす (斜めの面に出る縞模様を防ぐ)
    float NdotL = saturate(dot(N, L));
    float32_t3 p = worldPosition + N * s.normalBias * (1.5f - NdotL);
    float32_t4 lightPosition = mul(float32_t4(p, 1.0f), s.lightViewProjection);
    float32_t3 ndc = lightPosition.xyz / lightPosition.w;
    float32_t2 uv = ndc.xy * float32_t2(0.5f, -0.5f) + 0.5f;
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || ndc.z > 1.0f)
    {
        return 1.0f;    // 範囲の外 : 影なし
    }
    float depth = ndc.z - s.depthBias;

    // 4x4 の点で比べて平均する (比較サンプラーが 2x2 を補間するので、なめらかなふちになる)
    float step = max(s.softness, 0.0f) * s.texelSize;
    float sum = 0.0f;
    [unroll]
    for (int y = 0; y < 4; ++y)
    {
        [unroll]
        for (int x = 0; x < 4; ++x)
        {
            float32_t2 offset = (float32_t2(x, y) - 1.5f) * step;
            sum += shadowMap.SampleCmpLevelZero(shadowSampler, uv + offset, depth);
        }
    }
    float lit = sum / 16.0f;

    // 範囲の端に近づくほど影を薄くする (影がそこでぷっつり切れて見えないように)
    float fade = saturate((length(worldPosition - s.center) - s.radius * 0.85f) / max(s.radius * 0.15f, 1e-4f));
    lit = lerp(lit, 1.0f, fade);
    return lerp(1.0f, lit, saturate(s.strength));
}

// ============================================================
// ポイントライト・スポットライトの影
//   スポットライト : 光から見た透視投影のシャドウマップ (2D 配列。スポットライトの番号 = 配列の番号)
//   ポイントライト : 6 方向のキューブのシャドウマップ (キューブ配列。ポイントライトの番号 = キューブの番号)
//   C++ の ShadowMap::LocalConstants と 1:1
// ============================================================
static const int32_t kMaxLocalShadows = 4;

struct LocalShadowConstants
{
    float32_t4x4 spotViewProjection[kMaxLocalShadows];  // ワールド → スポットライトから見た画面
    float32_t4 spotParams[kMaxLocalShadows];            // x : 影あり (1), y : 奥行きのずらし, z : 距離 1 での 1 ピクセルの大きさ, w : 未使用
    float32_t4 pointParams[kMaxLocalShadows];           // x : 影あり (1), y : near, z : far, w : 奥行きのずらし
    float32_t4 settings;                                // x : 面の向きへのずらし (ピクセル数), y : ぼかし (ピクセル数), z : 濃さ, w : ポイントの 1 ピクセルの大きさ (距離 1 で)
};

// スポットライト index の影 (1 = 光が届く)。distance : ライトから面までの距離
float SampleSpotShadow(LocalShadowConstants s, Texture2DArray<float> shadowMaps, SamplerComparisonState shadowSampler,
    int32_t index, float32_t3 worldPosition, float32_t3 N, float32_t3 L, float distance)
{
    float32_t4 params = s.spotParams[index];
    if (params.x < 0.5f)
    {
        return 1.0f;
    }
    // 遠くほど 1 ピクセルが大きくなるので、ずらしも距離に比例させる
    float texelWorld = params.z * distance;
    float NdotL = saturate(dot(N, L));
    float32_t3 p = worldPosition + N * s.settings.x * texelWorld * (1.5f - NdotL);
    float32_t4 lightPosition = mul(float32_t4(p, 1.0f), s.spotViewProjection[index]);
    if (lightPosition.w <= 0.0f)
    {
        return 1.0f;
    }
    float32_t3 ndc = lightPosition.xyz / lightPosition.w;
    float32_t2 uv = ndc.xy * float32_t2(0.5f, -0.5f) + 0.5f;
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || ndc.z > 1.0f)
    {
        return 1.0f;
    }
    float depth = ndc.z - params.y;
    uint32_t width, height, elements;
    shadowMaps.GetDimensions(width, height, elements);
    float step = max(s.settings.y, 0.0f) / float(width);
    float sum = 0.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            sum += shadowMaps.SampleCmpLevelZero(shadowSampler, float32_t3(uv + float32_t2(x, y) * step, float(index)), depth);
        }
    }
    return lerp(1.0f, sum / 9.0f, saturate(s.settings.z));
}

// ポイントライト index の影 (1 = 光が届く)
float SamplePointShadow(LocalShadowConstants s, TextureCubeArray<float> shadowMaps, SamplerComparisonState shadowSampler,
    int32_t index, float32_t3 worldPosition, float32_t3 N, float32_t3 L, float32_t3 lightPosition)
{
    float32_t4 params = s.pointParams[index];
    if (params.x < 0.5f)
    {
        return 1.0f;
    }
    float distance = length(worldPosition - lightPosition);
    float texelWorld = s.settings.w * distance;
    float NdotL = saturate(dot(N, L));
    float32_t3 p = worldPosition + N * s.settings.x * texelWorld * (1.5f - NdotL);
    float32_t3 v = p - lightPosition;
    // キューブの面ごとの透視投影の奥行き (一番大きい軸の長さ = その面から見た奥行き)
    float z = max(abs(v.x), max(abs(v.y), abs(v.z)));
    float nearZ = params.y, farZ = params.z;
    if (z >= farZ)
    {
        return 1.0f;
    }
    float depth = farZ / (farZ - nearZ) - (farZ * nearZ) / ((farZ - nearZ) * max(z, 1e-4f)) - params.w;
    // 向きを少しずつずらして 8 回比べる (ふちをぼかす)
    float spread = max(s.settings.y, 0.0f) * texelWorld;
    float sum = 0.0f;
    [unroll]
    for (int k = 0; k < 8; ++k)
    {
        float32_t3 offset = float32_t3((k & 1) ? 1.0f : -1.0f, (k & 2) ? 1.0f : -1.0f, (k & 4) ? 1.0f : -1.0f) * spread * 0.577f;
        sum += shadowMaps.SampleCmpLevelZero(shadowSampler, float32_t4(v + offset, float(index)), depth);
    }
    return lerp(1.0f, sum / 8.0f, saturate(s.settings.z));
}
