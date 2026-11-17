#include "Water.hlsli"

WaterVertexOutput main(uint32_t vertexId : SV_VertexID)
{
    WaterVertexOutput output;

    // ---- 水面のマス : 6 頂点で 1 マス (三角形 2 つ) ----
    const uint32_t2 kCorners[6] = {
        uint32_t2(0u, 0u), uint32_t2(0u, 1u), uint32_t2(1u, 0u),
        uint32_t2(1u, 0u), uint32_t2(0u, 1u), uint32_t2(1u, 1u)
    };
    uint32_t resolution = max((uint32_t)gWater.gridResolution, 1u);
    uint32_t quad = vertexId / 6u;
    uint32_t2 cell = uint32_t2(quad % resolution, quad / resolution) + kCorners[vertexId % 6u];
    float32_t2 local = (float32_t2(cell) / (float)resolution * 2.0f - 1.0f) * gWater.halfSize;
    float32_t2 xz = gWater.center + local;

    // ---- うねり + 歩いた跡の波 ----
    float fade = WaterEdgeFade(xz);
    float32_t4 wave = WaterGerstner(xz, fade);
    float32_t3 position = float32_t3(xz.x + wave.x, gWater.surfaceY + wave.y, xz.y + wave.z);
    position.y += WaterRippleHeight(xz);

    output.position = mul(float32_t4(position, 1.0f), gCamera.viewProjection);
    output.worldPosition = position;
    output.baseXZ = xz;
    output.crest = wave.w;
    return output;
}
