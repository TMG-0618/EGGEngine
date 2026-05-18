// Blur.PS.hlsl
// visionValue から sigma を求め、9tap Gaussian Blur を掛ける。
// visionValue == 1.0 のとき sigma == 0 → そのまま表示。
// 離れるほど sigma が大きくなりぼやける。

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

// b0: Blur パラメータ
cbuffer BlurParam : register(b0)
{
    float  gSigma;       // ぼかし強度 (0 = ぼかしなし)
    float2 gTexelSize;   // 1/width, 1/height
    float  gPadding;
};

Texture2D<float4> gSceneTexture : register(t0);
SamplerState      gSampler      : register(s0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

// 1D Gaussian ウェイト (正規化済み)
// sigma に応じてオフセット±1,±2,±3,±4 の 9tap
static const int   KERNEL_HALF = 4;

float GaussianWeight(float offset, float sigma)
{
    return exp(-(offset * offset) / (2.0f * sigma * sigma));
}

PixelShaderOutput main(VSOutput input)
{
    PixelShaderOutput output;

    // sigma がほぼ 0 ならそのまま出力（除算を避ける）
    if (gSigma < 0.001f)
    {
        output.color = gSceneTexture.Sample(gSampler, input.uv);
        return output;
    }

    // 2pass Gaussian を 1pass で近似（横→縦の分離フィルタ）
    float4 colorSum  = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float  weightSum = 0.0f;

    // 横方向
    for (int ix = -KERNEL_HALF; ix <= KERNEL_HALF; ++ix)
    {
        float wx = GaussianWeight((float)ix, gSigma);
        float2 uvX = input.uv + float2(gTexelSize.x * ix, 0.0f);
        colorSum  += gSceneTexture.Sample(gSampler, uvX) * wx;
        weightSum += wx;
    }
    float4 hBlur = colorSum / weightSum;

    // 縦方向（横ブラー結果を使いたいが 1pass 近似なので
    // 縦は元テクスチャからサンプルして最後に平均する）
    colorSum  = float4(0.0f, 0.0f, 0.0f, 0.0f);
    weightSum = 0.0f;
    for (int iy = -KERNEL_HALF; iy <= KERNEL_HALF; ++iy)
    {
        float wy = GaussianWeight((float)iy, gSigma);
        float2 uvY = input.uv + float2(0.0f, gTexelSize.y * iy);
        colorSum  += gSceneTexture.Sample(gSampler, uvY) * wy;
        weightSum += wy;
    }
    float4 vBlur = colorSum / weightSum;

    // 横・縦の平均（真の 2pass より少し甘いが軽量）
    output.color = (hBlur + vBlur) * 0.5f;
    return output;
}
