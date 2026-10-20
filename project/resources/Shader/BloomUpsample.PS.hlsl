#include "PostProcess.hlsli"

// ブルーム : 1 つ小さい段を、ぼかしながら (テントフィルタ) 拡大して足す (足すのはブレンドで)
float32_t4 main(PostVertexOutput input) : SV_TARGET0
{
    float32_t4 d = gPost.texelSize.xyxy * float32_t4(1.0f, 1.0f, -1.0f, 0.0f);
    float32_t3 s = Sample(input.uv - d.xy).rgb;
    s += Sample(input.uv - d.wy).rgb * 2.0f;
    s += Sample(input.uv - d.zy).rgb;
    s += Sample(input.uv + d.zw).rgb * 2.0f;
    s += Sample(input.uv).rgb * 4.0f;
    s += Sample(input.uv + d.xw).rgb * 2.0f;
    s += Sample(input.uv + d.zy).rgb;
    s += Sample(input.uv + d.wy).rgb * 2.0f;
    s += Sample(input.uv + d.xy).rgb;
    return float32_t4(s * (1.0f / 16.0f) * gPost.bloomScatter, 1.0f);
}
