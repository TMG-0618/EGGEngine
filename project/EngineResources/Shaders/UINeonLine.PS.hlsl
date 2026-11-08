#include "UINeonLine.hlsli"

float2 PointAt(uint i)
{
    const float4 pair = gPoints[i >> 1];
    return (i & 1) ? pair.zw : pair.xy;
}

// 点 p から線分 ab までの距離
float SegmentDistance(float2 p, float2 a, float2 b)
{
    const float2 ab = b - a;
    const float t = saturate(dot(p - a, ab) / max(dot(ab, ab), 1e-6f));
    return length(p - (a + ab * t));
}

float4 main(NeonVSOutput input) : SV_TARGET
{
    const uint count = (uint)gScreen.z;
    const float2 p = input.local;
    float d = 1e9f;
    [loop]
    for (uint i = 0; i + 1 < count; ++i)
    {
        d = min(d, SegmentDistance(p, PointAt(i), PointAt(i + 1)));
    }

    // 芯 : 太さの中は明るく、縁は 1 ピクセルでなめらかに落とす
    const float halfCore = gWidths.x * 0.5f;
    const float core = saturate(halfCore + 0.75f - d) * saturate(halfCore + 0.75f);
    // にじみ : 近いほど強い (ガウス + 少し遠くまで届く弱い光)
    const float spread = max(gWidths.y, 0.5f);
    const float glow = exp(-(d * d) / (spread * spread)) + 0.12f * exp(-d / (spread * 1.2f));

    // 先頭 (一番新しい所) を少し明るく
    const float headDistance = length(p - float2(gHead.x, PointAt(max(count, 1u) - 1).y));
    const float head = gHead.y > 0.0f ? gHead.z * exp(-(headDistance * headDistance) / (gHead.y * gHead.y)) : 0.0f;

    // 線の両端で薄くする
    const float fadeLeft = gWidths.z > 0.0f ? saturate((p.x - gLineX.x) / gWidths.z) : 1.0f;
    const float fadeRight = gWidths.w > 0.0f ? saturate((gLineX.y - p.x) / gWidths.w) : 1.0f;
    const float fade = fadeLeft * fadeRight * gHead.w;

    float3 color = gCoreColor.rgb * core * gCoreColor.a + gGlowColor.rgb * glow * gGlowColor.a;
    color += (gCoreColor.rgb + gGlowColor.rgb) * 0.5f * head;
    color *= fade;
    // 加算で重ねる (光らせる) ときは rgb がそのまま足される。半透明で重ねるときは a を使う
    const float alpha = saturate(max(core * gCoreColor.a, glow * gGlowColor.a) + head) * fade;
    return float4(color, alpha);
}
