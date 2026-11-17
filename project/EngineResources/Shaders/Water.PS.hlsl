#include "Water.hlsli"

ConstantBuffer<EnvironmentConstants> gEnvironment : register(b2);
TextureCube<float32_t4> gEnvironmentMap : register(t1);
Texture2D<float> gSceneDepth : register(t2);
SamplerState gClampSampler : register(s0);

static const float kWaterPi = 3.14159265f;

// 水面の傾き (高さの XZ の微分) : うねり + さざ波 + 歩いた跡の波 + 雨の波紋
float32_t2 WaterSlope(float32_t2 xz, float fade)
{
    float32_t2 slope = float32_t2(0.0f, 0.0f);
    // うねり (Gerstner)。Q の分の横の動きは、法線では小さいので省く
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        float32_t4 w = gWater.waves[i];
        float theta = w.z * dot(w.xy, xz) - gWater.wavesB[i].x * gWater.time;
        slope += w.xy * (w.z * w.w * fade * cos(theta));
    }
    // さざ波 (ピクセルごと)
    [unroll]
    for (int j = 0; j < 4; ++j)
    {
        float32_t4 w = gWater.details[j];
        float theta = w.z * dot(w.xy, xz) - gWater.detailsB[j].x * gWater.time;
        slope += w.xy * (w.z * w.w * gWater.detailStrength * cos(theta));
    }
    // 歩いた跡の波 (となりのマスとの差)
    if ((gWater.flags & kWaterUseRipples) != 0u)
    {
        float e = gWater.rippleCellSize;
        slope.x += (WaterRippleHeight(xz + float32_t2(e, 0.0f)) - WaterRippleHeight(xz - float32_t2(e, 0.0f))) / (2.0f * e);
        slope.y += (WaterRippleHeight(xz + float32_t2(0.0f, e)) - WaterRippleHeight(xz - float32_t2(0.0f, e))) / (2.0f * e);
    }
    // 雨 (Rain) の波紋
    slope += WeatherRipples(gCamera, xz) * 0.6f;
    return slope;
}

// 泡の模様 (0〜1)。少しずつ流れる
float WaterFoamNoise(float32_t2 xz)
{
    float32_t2 p = xz * 1.7f + float32_t2(gWater.time * 0.11f, gWater.time * 0.07f);
    float32_t2 i = floor(p);
    float32_t2 f = frac(p);
    float32_t2 u = f * f * (3.0f - 2.0f * f);
    float n = lerp(lerp(WeatherHash21(i), WeatherHash21(i + float32_t2(1.0f, 0.0f)), u.x),
                   lerp(WeatherHash21(i + float32_t2(0.0f, 1.0f)), WeatherHash21(i + float32_t2(1.0f, 1.0f)), u.x), u.y);
    return n;
}

float32_t4 main(WaterVertexOutput input) : SV_TARGET0
{
    float fade = WaterEdgeFade(input.baseXZ);
    float32_t2 slope = WaterSlope(input.baseXZ, fade);
    float32_t3 N = normalize(float32_t3(-slope.x, 1.0f, -slope.y));
    float32_t3 toCamera = gCamera.worldPosition - input.worldPosition;
    float32_t3 V = normalize(toCamera);
    // 水面の裏 (水の中) から見ているときは、法線を裏返す
    if (dot(V, N) < 0.0f && V.y < 0.0f)
    {
        N = -N;
    }
    float NdotV = saturate(dot(N, V));

    // ---- 水の厚さ (カメラから見て、水面から底まで) ----
    float thickness = gWater.clarity * 2.0f;
    if ((gWater.flags & kWaterUseDepth) != 0u)
    {
        // 奥行き d = M22 + M32 / 距離 → 距離 = M32 / (d − M22)。
        //   (d は 1 以下、M22 = far / (far − near) は 1 より大きいので、d − M22 も M32 も負。割ると正になる)
        float depth = gSceneDepth.Load(int3(int2(input.position.xy), 0));
        float denominator = depth - gWater.projectionM22;
        float sceneDistance = denominator < -1e-7f ? gWater.projectionM32 / denominator : 1e6f;
        thickness = max(sceneDistance - input.position.w, 0.0f);
    }
    float body = 1.0f - exp(-thickness * 3.0f / gWater.clarity);           // 0 : 底が全部見える, 1 : 見えない
    float32_t3 waterColor = lerp(gWater.shallowColor.rgb, gWater.deepColor.rgb, saturate(thickness / (gWater.clarity * 1.5f)));

    // ---- 光 ----
    float32_t3 sun = gWater.sunColor * gWater.sunIntensity;
    float32_t3 ambient = EvaluateSH(RotateEnvironment(float32_t3(0.0f, 1.0f, 0.0f), gEnvironment), gEnvironment) * gEnvironment.diffuseIntensity;
    float32_t3 bodyColor = waterColor * (ambient + sun * saturate(gWater.toSun.y) * 0.35f);

    // 映り込み (空)
    float32_t3 R = reflect(-V, N);
    R.y = abs(R.y);     // 水面の下を映さない (波の裏で、空が地面の色にならないように)
    float lod = gWater.roughness * max(gEnvironment.prefilterMipCount - 1.0f, 0.0f);
    float32_t3 sky = gEnvironmentMap.SampleLevel(gClampSampler, RotateEnvironment(R, gEnvironment), lod).rgb * gEnvironment.specularIntensity;
    if (gEnvironment.specularIntensity <= 0.0f)
    {
        sky = gWater.skyColor.rgb;
    }
    float fresnel = 0.02f + 0.98f * pow(1.0f - NdotV, 5.0f);

    // 太陽のハイライト (GGX)
    float32_t3 H = normalize(gWater.toSun + V);
    float NdotH = saturate(dot(N, H));
    float NdotL = saturate(dot(N, gWater.toSun));
    float alpha = gWater.roughness * gWater.roughness;
    float a2 = alpha * alpha;
    float dTerm = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    float distribution = a2 / (kWaterPi * dTerm * dTerm);
    float32_t3 specular = sun * distribution * fresnel * NdotL * 0.25f;

    // ---- 泡 : 岸 (水が浅い所) と波の山 ----
    float noise = WaterFoamNoise(input.baseXZ);
    float shore = gWater.shoreFoam > 0.0f ? 1.0f - saturate(thickness / gWater.shoreFoam) : 0.0f;
    float crest = saturate((input.crest - (1.0f - gWater.crestFoam)) * 2.5f) * gWater.crestFoam;
    float foam = saturate(max(shore * 0.85f, crest) * smoothstep(0.25f, 0.75f, noise + shore * 0.3f));

    // ---- 合わせる (アルファを掛けた色。下の物は (1 - a) だけ残る) ----
    float32_t3 color = bodyColor * body * (1.0f - fresnel) + sky * fresnel * gWater.reflection + specular;
    float a = 1.0f - (1.0f - body) * (1.0f - fresnel);
    float32_t3 foamLight = gWater.foamColor.rgb * (ambient + sun * saturate(gWater.toSun.y));
    color = lerp(color, foamLight, foam);
    a = max(a, foam);
    // 岸のすぐ近く (厚さ 0) は、ふちがくっきり出ないように薄くする
    float edge = saturate(thickness / 0.03f);
    color *= edge;
    a *= edge;

    color = ApplyExposureTonemap(color, gEnvironment);
    return float32_t4(color, saturate(a));
}
