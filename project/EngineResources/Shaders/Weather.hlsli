// ============================================================
// Weather : 雨で濡れた見た目 (Rain コンポーネント) と水たまり (Puddle コンポーネント)
//   カメラの定数 (b2、CameraOcclusion.hlsli の struct Camera) の wet* と puddles を使う。
//   どちらも無い (wetWetness が 0 で、水たまりが 0 個) なら何もしない
//
//   ・濡れ       : 上を向いた面ほど濡れる (下を向いた面は濡れない)。色が暗くなり、ツルツルになる (粗さが下がる)
//   ・水たまり   : Puddle コンポーネントで置いた形 (ローカルの XZ の多角形)。近くの上向きの面 (地形) に貼るように描く。
//                  中は水の面 (水面の向きのツルツルの面) で、下の色は暗く透けて見える。まわりは少し湿って暗い
//                  雨が降っていなくても水たまりは残る (波紋は、雨が降っているときだけ)
//   ・波紋       : 雨粒が落ちた所に、広がって消える輪。マス (wetRippleSize) ごとに時間をずらして出す。
//                  水たまりの中は強く、ただ濡れている所は弱く出る (テクスチャは使わず、式で作る)
//
//   PBR (PBRLighting.hlsli)     : ApplyWeatherPBR で素材を書き換えてから、いつものライトの計算をする (映り込みは環境マップ)
//   今まで通りの描き方 (Object3d) : ApplyWeatherLegacy + WeatherLegacyReflection (環境マップが無いので、決めた色を映す)
// ============================================================
#ifndef WEATHER_HLSLI
#define WEATHER_HLSLI

// 0〜1 の乱数 (マスの番号から)
float WeatherHash21(float32_t2 p)
{
    p = frac(p * float32_t2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

// 波紋 1 層 : p はマスの単位。返すのは水面の傾き (高さの XZ の微分。マスの単位)
//   マスごとに 1 秒に約 1.2 回、雨粒が落ちる「機会」があり、density の割合で実際に落ちる
//   落ちる場所はマスの中でばらばら。輪は半径 0.45 マスまで広がりながら弱くなる
float32_t2 WeatherRippleLayer(float32_t2 p, float time, float density, float seed)
{
    const float kRate = 1.2f;
    float32_t2 cell = floor(p);
    float32_t2 f = frac(p);
    float cycle = time * kRate + WeatherHash21(cell + seed);
    float id = floor(cycle);
    float phase = frac(cycle);
    if (WeatherHash21(cell + id * 7.13f + seed + 0.5f) > density)
    {
        return float32_t2(0.0f, 0.0f);
    }
    float32_t2 center = 0.2f + 0.6f * float32_t2(WeatherHash21(cell + id * 3.1f + seed + 1.7f), WeatherHash21(cell + id * 5.3f + seed + 9.2f));
    float32_t2 d = f - center;
    float r = length(d);
    if (r < 1e-4f)
    {
        return float32_t2(0.0f, 0.0f);
    }
    // 高さ h(u) = A sin(k u) exp(-(w u)^2)、u = 輪からの距離。その傾き dh/du を、外向きの向きに掛ける
    const float k = 40.0f;      // 輪の細かさ
    const float w = 16.0f;      // 輪の幅 (大きいほど細い)
    float u = r - phase * 0.45f;
    float strength = (1.0f - phase) * (1.0f - phase);
    float envelope = exp(-(w * u) * (w * u));
    float slope = strength * envelope * (cos(k * u) - 2.0f * w * w * u * sin(k * u) / k);
    return d / r * slope;
}

// 波紋の傾き (ワールドの XZ。大きいほど面が傾く)
float32_t2 WeatherRipples(Camera camera, float32_t2 xz)
{
    if (camera.wetRippleStrength <= 0.0f || camera.wetRippleDensity <= 0.0f)
    {
        return float32_t2(0.0f, 0.0f);
    }
    float32_t2 p = xz / max(camera.wetRippleSize, 0.05f);
    float32_t2 slope = WeatherRippleLayer(p, camera.wetTime, camera.wetRippleDensity, 0.0f)
        + WeatherRippleLayer(p * 1.13f + float32_t2(0.5f, 0.31f), camera.wetTime + 0.37f, camera.wetRippleDensity, 13.7f)
        + WeatherRippleLayer(p * 0.87f + float32_t2(0.27f, 0.71f), camera.wetTime + 0.71f, camera.wetRippleDensity, 29.3f);
    return slope * camera.wetRippleStrength;
}

// 水たまりの形の i 番目の点 (ローカルの xz)
float32_t2 PuddlePoint(PuddleGpu puddle, uint32_t i)
{
    float32_t4 pair = puddle.points[i >> 1];
    return (i & 1u) ? pair.zw : pair.xy;
}

// 多角形までの符号付きの距離 (中は負、外は正)
float PuddleSignedDistance(PuddleGpu puddle, float32_t2 p)
{
    uint32_t count = min((uint32_t)puddle.pointCount, 32u);
    float32_t2 first = PuddlePoint(puddle, 0u);
    float d = dot(p - first, p - first);
    float s = 1.0f;
    uint32_t j = count - 1u;
    for (uint32_t i = 0u; i < count; ++i)
    {
        float32_t2 vi = PuddlePoint(puddle, i);
        float32_t2 vj = PuddlePoint(puddle, j);
        float32_t2 e = vj - vi;
        float32_t2 w = p - vi;
        float32_t2 b = w - e * saturate(dot(w, e) / max(dot(e, e), 1e-8f));
        d = min(d, dot(b, b));
        // 横の線との交差の数で、中か外かを決める
        bool c0 = p.y >= vi.y;
        bool c1 = p.y < vj.y;
        bool c2 = e.x * w.y > e.y * w.x;
        if ((c0 && c1 && c2) || (!c0 && !c1 && !c2))
        {
            s = -s;
        }
        j = i;
    }
    return s * sqrt(d);
}

// 濡れ具合 (この点の)
struct WeatherSample
{
    float wet;              // 0〜1 : 雨で濡れている量
    float puddle;           // 0〜1 : 水たまりの中
    float rim;              // 0〜1 : 水たまりのまわりの湿った所 (少し暗い)
    float32_t2 slope;       // 波紋の傾き
    float32_t3 waterUp;     // 水面の向き
    float darkening;        // 水の下の色が暗くなる量
    float32_t4 waterColor;  // 水の色 (a = 濁り)
};

WeatherSample SampleWeather(Camera camera, float32_t3 worldPosition, float32_t3 geometryNormal)
{
    WeatherSample s;
    s.wet = 0.0f;
    s.puddle = 0.0f;
    s.rim = 0.0f;
    s.slope = float32_t2(0.0f, 0.0f);
    s.waterUp = float32_t3(0.0f, 1.0f, 0.0f);
    s.darkening = 0.65f;
    s.waterColor = float32_t4(0.0f, 0.0f, 0.0f, 0.0f);
    uint32_t puddleCount = min(camera.puddleCount, kMaxPuddles);
    if (camera.wetWetness <= 0.001f && puddleCount == 0u)
    {
        return s;
    }
    float32_t3 n = normalize(geometryNormal);

    // ---- 雨の濡れ : 上向き 1、横向き 0.55、下向き 0 (軒下・天井は濡れない) ----
    s.wet = saturate(camera.wetWetness) * saturate(n.y * 0.7f + 0.55f);

    // ---- 水たまり : 範囲の中にある物だけ、形との距離を測る ----
    float rippleScale = 0.0f;
    for (uint32_t i = 0u; i < puddleCount; ++i)
    {
        PuddleGpu puddle = camera.puddles[i];
        float32_t3 local = mul(float32_t4(worldPosition, 1.0f), puddle.worldToLocal).xyz;
        if (abs(local.y) > puddle.heightRange)
        {
            continue;
        }
        if (local.x < puddle.bounds.x || local.z < puddle.bounds.y || local.x > puddle.bounds.z || local.z > puddle.bounds.w)
        {
            continue;
        }
        // 水面の向きを向いた面だけ (地形の坂・段差の横には貼らない)
        float facing = dot(n, puddle.up);
        float flat = smoothstep(0.82f, 0.94f, facing);
        if (flat <= 0.0f)
        {
            continue;
        }
        float vertical = 1.0f - smoothstep(puddle.heightRange * 0.6f, puddle.heightRange, abs(local.y));
        float d = PuddleSignedDistance(puddle, local.xz);
        float inside = saturate(-d / max(puddle.edgeSoftness, 1e-3f)) * flat * vertical;
        float rim = (1.0f - saturate(d / max(puddle.rimWidth, 1e-3f))) * flat * vertical;
        if (inside > s.puddle)
        {
            s.puddle = inside;
            s.waterUp = puddle.up;
            s.darkening = puddle.darkening;
            s.waterColor = puddle.waterColor;
            rippleScale = puddle.ripples;
        }
        s.rim = max(s.rim, rim);
    }

    // ---- 波紋 : 水たまりの中は強く、雨で濡れているだけの平らな面は弱く ----
    float rippleAmount = max(0.25f * s.wet * smoothstep(0.6f, 0.95f, n.y), s.puddle * rippleScale);
    if (rippleAmount > 0.001f)
    {
        s.slope = WeatherRipples(camera, worldPosition.xz) * rippleAmount;
    }
    return s;
}

// 波紋で揺れた水面の法線
float32_t3 WeatherWaterNormal(float32_t3 up, float32_t2 slope)
{
    return normalize(up + float32_t3(-slope.x * 0.6f, 0.0f, -slope.y * 0.6f));
}

// 水たまりの中の色 (下の物が暗く透けて、水の色が少し混ざる)
float32_t3 WeatherUnderwaterColor(WeatherSample s, float32_t3 albedo)
{
    float32_t3 under = albedo * (1.0f - saturate(s.darkening));
    return lerp(under, s.waterColor.rgb, saturate(s.waterColor.a));
}

// PBR : 素材を濡れた物にする (ライトの計算の前に呼ぶ)
//   N はノーマルマップで曲げた後の法線、geometryNormal は形そのものの法線
void ApplyWeatherPBR(Camera camera, float32_t3 worldPosition, float32_t3 geometryNormal,
    inout float32_t3 albedo, inout float roughness, inout float metallic, inout float32_t3 N)
{
    WeatherSample s = SampleWeather(camera, worldPosition, geometryNormal);
    float damp = max(s.wet, s.rim * 0.8f);      // 雨か、水たまりのまわりで湿っている量
    if (damp <= 0.0f && s.puddle <= 0.0f)
    {
        return;
    }
    // 濡れると、水が染み込んだ所の色が暗くなる (金属は染み込まないので暗くならない)
    float porous = (1.0f - metallic);
    albedo *= lerp(1.0f, 1.0f - saturate(camera.wetDarkening > 0.0f ? camera.wetDarkening : 0.45f), damp * porous);
    // 表面に水の膜ができて、ツルツルになる
    roughness = lerp(roughness, min(roughness, 0.12f), damp * 0.9f);
    // 弱い波紋 (水たまりの外)
    N = normalize(N + float32_t3(-s.slope.x, 0.0f, -s.slope.y) * 0.4f * (1.0f - s.puddle));

    // 水たまり : 下の物は水越しに暗く見え、表面は水 (鏡のような面)
    albedo = lerp(albedo, WeatherUnderwaterColor(s, albedo), s.puddle);
    roughness = lerp(roughness, 0.03f, s.puddle);
    metallic = lerp(metallic, 0.0f, s.puddle);
    N = normalize(lerp(N, WeatherWaterNormal(s.waterUp, s.slope), s.puddle));
}

// 今まで通りの描き方 : 色と法線を書き換えて、光沢の強さ (0〜1) を返す (WeatherLegacyReflection に渡す)
float ApplyWeatherLegacy(Camera camera, float32_t3 worldPosition, float32_t3 geometryNormal,
    inout float32_t3 albedo, inout float32_t3 N)
{
    WeatherSample s = SampleWeather(camera, worldPosition, geometryNormal);
    float damp = max(s.wet, s.rim * 0.8f);
    if (damp <= 0.0f && s.puddle <= 0.0f)
    {
        return 0.0f;
    }
    albedo *= lerp(1.0f, 1.0f - saturate(camera.wetDarkening > 0.0f ? camera.wetDarkening : 0.45f), damp);
    albedo = lerp(albedo, WeatherUnderwaterColor(s, albedo), s.puddle);
    N = normalize(N + float32_t3(-s.slope.x, 0.0f, -s.slope.y) * 0.4f * (1.0f - s.puddle));
    N = normalize(lerp(N, WeatherWaterNormal(s.waterUp, s.slope), s.puddle));
    return saturate(max(damp * 0.6f, s.puddle));
}

// 今まで通りの描き方 : 濡れた面の映り込みと、太陽の鋭いハイライト (最後に足す)
//   L : 表面から太陽への向き、sun : 太陽の光 (色 × 強さ × 影)
float32_t3 WeatherLegacyReflection(Camera camera, float gloss, float32_t3 N, float32_t3 V, float32_t3 L, float32_t3 sun)
{
    if (gloss <= 0.0f)
    {
        return float32_t3(0.0f, 0.0f, 0.0f);
    }
    float NdotV = saturate(dot(N, V));
    float fresnel = 0.02f + 0.98f * pow(1.0f - NdotV, 5.0f);
    float32_t3 H = normalize(L + V);
    float highlight = pow(saturate(dot(N, H)), lerp(80.0f, 600.0f, gloss)) * lerp(1.5f, 6.0f, gloss) * saturate(dot(N, L));
    // 雨が無いとき (水たまりだけ) は、映す色がまだ決まっていないので、灰色の空にする
    float32_t4 sky = camera.wetReflectionColor.a > 0.0f ? camera.wetReflectionColor : float32_t4(0.45f, 0.5f, 0.55f, 1.0f);
    float32_t3 reflection = sky.rgb * sky.a * fresnel;
    return (reflection + sun * highlight * (0.25f + 0.75f * fresnel)) * gloss;
}

#endif
