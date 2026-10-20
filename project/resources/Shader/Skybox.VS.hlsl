#include "Skybox.hlsli"

// 画面全体を覆う三角形 1 枚 (頂点バッファなし)。奥行きは一番奥 (1.0) なので、既に描いた物の後ろにだけ出る
SkyboxVertexOutput main(uint32_t vertexId : SV_VertexID)
{
    float32_t2 uv = float32_t2((vertexId << 1) & 2, vertexId & 2);
    SkyboxVertexOutput output;
    output.ndc = uv * float32_t2(2.0f, -2.0f) + float32_t2(-1.0f, 1.0f);
    output.position = float32_t4(output.ndc, 1.0f, 1.0f);
    return output;
}
