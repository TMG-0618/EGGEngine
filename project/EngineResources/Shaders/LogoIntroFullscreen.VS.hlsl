#include "LogoIntro.hlsli"

struct FullscreenOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 uv : TEXCOORD0;
};

// 画面全体を覆う三角形 1 枚 (頂点バッファなし)。一番奥 (z = 1) に置く
FullscreenOutput main(uint32_t vertexId : SV_VertexID)
{
    FullscreenOutput output;
    output.uv = float32_t2((vertexId << 1) & 2, vertexId & 2);
    output.position = float32_t4(output.uv * float32_t2(2.0f, -2.0f) + float32_t2(-1.0f, 1.0f), 1.0f, 1.0f);
    return output;
}
