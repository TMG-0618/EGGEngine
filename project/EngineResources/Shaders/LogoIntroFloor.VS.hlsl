#include "LogoIntro.hlsli"

struct FloorOutput
{
    float32_t4 position : SV_POSITION;
    float32_t3 world : TEXCOORD0;
};

// 床 : 大きな四角 1 枚 (頂点バッファなし。三角形 2 枚)
FloorOutput main(uint32_t vertexId : SV_VertexID)
{
    static const float32_t2 kCorners[6] = { float32_t2(-1, -1), float32_t2(-1, 1), float32_t2(1, 1), float32_t2(-1, -1), float32_t2(1, 1), float32_t2(1, -1) };
    float32_t2 c = kCorners[vertexId];
    float32_t3 world = float32_t3(c.x * 60.0f, gFloorY, c.y * 40.0f + 30.0f);
    FloorOutput output;
    output.world = world;
    output.position = mul(float32_t4(world, 1.0f), gViewProjection);
    return output;
}
