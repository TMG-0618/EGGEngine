// Blur.VS.hlsl
// インデックスバッファなしでフルスクリーントライアングルを生成する。
// IAからは何も受け取らず、SV_VertexID だけで UV と座標を計算する。

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

VSOutput main(uint vertexID : SV_VertexID)
{
    // vertexID: 0,1,2 で画面全体を覆う大きな三角形を作る
    float2 uv = float2((vertexID << 1) & 2, vertexID & 2);
    VSOutput output;
    output.uv       = uv;
    output.position = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    return output;
}
