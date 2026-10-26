#include "UINeonLine.hlsli"

// 頂点バッファは使わない。SV_VertexID (0〜3) から四角の角を作る (三角形 2 枚のストリップ)
NeonVSOutput main(uint id : SV_VertexID)
{
    const float2 corner = float2(id & 1, id >> 1);
    const float2 pixel = gRect.xy + corner * gRect.zw;
    NeonVSOutput output;
    output.position = float4(pixel.x / gScreen.x * 2.0f - 1.0f, 1.0f - pixel.y / gScreen.y * 2.0f, 0.0f, 1.0f);
    output.local = corner * gRect.zw;
    return output;
}
