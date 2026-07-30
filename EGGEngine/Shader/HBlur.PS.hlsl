struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

// b0: Blur パラメータ
cbuffer BlurParam : register(b0)
{
    float gSigma; // ぼかし強度 (0 = ぼかしなし)
    float2 gTexelSize; // 1/width, 1/height
    float gPadding;
};

Texture2D<float4> gSceneTexture : register(t0);
SamplerState gSampler : register(s0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

// 1D Gaussian ウェイト (正規化済み)
// sigma に応じてオフセット±1,±2,±3,±4 の 9tap
static const int KERNEL_HALF = 4;

float GaussianWeight(float offset, float sigma)
{
    return exp(-(offset * offset) / (2.0f * sigma * sigma));
}

//横方向Blur
PixelShaderOutput main(VSOutput input)
{
    PixelShaderOutput output;
    if (gSigma < 0.001f)
    {
        output.color = gSceneTexture.Sample(gSampler, input.uv);
        return output;
    }
    float4 colorSum = float4(0, 0, 0, 0);
    float weightSum = 0.0f;
    for (int ix = -KERNEL_HALF; ix <= KERNEL_HALF; ++ix)
    {
        float w = GaussianWeight((float) ix, gSigma); 
        colorSum += gSceneTexture.Sample(gSampler,input.uv + float2(gTexelSize.x * ix, 0.0f)) * w;
        weightSum += w;
    }
    output.color = colorSum / weightSum;
    return output;
}