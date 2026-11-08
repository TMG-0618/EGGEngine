#include "PostProcess.hlsli"

// ブルーム : 半分の大きさにする
float32_t4 main(PostVertexOutput input) : SV_TARGET0
{
    return float32_t4(Downsample13(input.uv, gPost.texelSize), 1.0f);
}
