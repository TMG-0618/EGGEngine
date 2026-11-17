#include "Rain.hlsli"

// 番号から 0〜1 の乱数 (PCG ハッシュ)
uint32_t RainHash(uint32_t v)
{
    uint32_t state = v * 747796405u + 2891336453u;
    uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float RainRandom(uint32_t v)
{
    return float(RainHash(v) & 0x00FFFFFFu) / 16777216.0f;
}

RainVertexOutput main(uint32_t vertexId : SV_VertexID, uint32_t instanceId : SV_InstanceID)
{
    RainVertexOutput output;

    // ---- 雨粒の位置 ----
    //   箱の上から下まで落ちる時間 (cycle) ごとに、上に戻って、新しい横の位置から落ち直す
    float height = max(gRain.areaSize.y, 0.1f);
    float speed = max(gRain.fallSpeed, 0.1f);
    float cycleSeconds = height / speed;
    float progress = RainRandom(instanceId * 3u + 1u) + gRain.time / cycleSeconds;
    float cycleId = floor(progress);
    float t = progress - cycleId;               // 0 = 箱の上、1 = 箱の下
    uint32_t seed = instanceId * 7919u + uint32_t(int(cycleId) * 104729);

    float32_t2 start = float32_t2(RainRandom(seed + 11u), RainRandom(seed + 23u)) * gRain.areaSize.xz;
    float32_t2 xz = start + gRain.wind.xz * (t * cycleSeconds);
    // 箱の中に折り返す (箱がカメラに付いて動いても、雨粒はワールドに止まって見える)
    float32_t2 halfSize = max(gRain.areaSize.xz, 0.1f) * 0.5f;
    xz = gRain.center.xz + (frac((xz - gRain.center.xz) / (halfSize * 2.0f) + 0.5f) - 0.5f) * (halfSize * 2.0f);
    float32_t3 head = float32_t3(xz.x, gRain.center.y + height * 0.5f - t * height, xz.y);

    // ---- 雨粒の線 (落ちる向きに伸ばし、カメラの方を向く四角形) ----
    float32_t3 direction = normalize(float32_t3(gRain.wind.x, -speed, gRain.wind.z));
    float32_t3 tail = head - direction * gRain.dropLength;
    float32_t3 toCamera = gRain.cameraPosition - head;
    float distance = length(toCamera);
    float32_t3 side = cross(direction, toCamera / max(distance, 1e-4f));
    side = dot(side, side) > 1e-6f ? normalize(side) : float32_t3(1.0f, 0.0f, 0.0f);
    // 遠くの雨粒は細すぎてちらつくので、太くして薄くする
    float widen = max(1.0f, distance / 12.0f);

    // 6 頂点 : (横, 後ろ/先)
    const float32_t2 kCorners[6] = {
        float32_t2(-1.0f, 0.0f), float32_t2(1.0f, 0.0f), float32_t2(-1.0f, 1.0f),
        float32_t2(-1.0f, 1.0f), float32_t2(1.0f, 0.0f), float32_t2(1.0f, 1.0f)
    };
    float32_t2 corner = kCorners[vertexId % 6u];
    float32_t3 position = lerp(tail, head, corner.y) + side * (corner.x * gRain.dropWidth * 0.5f * widen);
    output.position = mul(float32_t4(position, 1.0f), gRain.viewProjection);
    output.local = corner;

    // ---- 薄くする所 : 箱の横のふち・上下のふち・カメラのすぐ前 ----
    float32_t2 edge = abs(xz - gRain.center.xz) / halfSize;
    float fade = 1.0f - smoothstep(0.75f, 1.0f, max(edge.x, edge.y));
    fade *= smoothstep(0.0f, 0.08f, t) * (1.0f - smoothstep(0.92f, 1.0f, t));
    fade *= smoothstep(gRain.nearFade * 0.3f, max(gRain.nearFade, 0.01f), distance);
    output.fade = fade / widen;
    return output;
}
