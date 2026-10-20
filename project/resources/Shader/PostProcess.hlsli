// ============================================================
// ポストプロセス (ブルーム・色の調整) 共通
//   C++ の PostProcess::Constants と 1:1
// ============================================================

struct PostVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 uv : TEXCOORD0;
};

struct PostConstants
{
    float32_t2 texelSize;           // 読む画像の 1 ピクセル (UV)
    float32_t exposure;             // 露出 (倍率)
    float32_t bloomThreshold;       // にじませる明るさのしきい値
    float32_t bloomKnee;            // しきい値の前後のなめらかさ (明るさの幅)
    float32_t bloomIntensity;
    float32_t bloomScatter;         // 下の段を足す強さ (広がり)
    int32_t tonemap;                // 0 : なし, 1 : ACES, 2 : Neutral, 3 : Reinhard
    float32_t4 bloomTint;
    float32_t4 whiteBalance;        // 色温度・色かぶりの倍率 (rgb)
    float32_t4 colorFilter;         // 全体に掛ける色 (リニア)
    float32_t4 lift;                // 暗い所に足す色
    float32_t4 gamma;               // 中間の明るさ
    float32_t4 gain;                // 明るい所に掛ける色
    float32_t contrast;
    float32_t saturation;
    float32_t vignetteIntensity;
    float32_t vignetteSmoothness;
    float32_t grain;
    float32_t time;                 // 粒子の模様を毎フレーム変える
    float32_t aspect;               // 画面の横 / 縦
    int32_t bloomEnabled;
};

ConstantBuffer<PostConstants> gPost : register(b0);
Texture2D<float32_t4> gSource : register(t0);
Texture2D<float32_t4> gSource2 : register(t1);
SamplerState gLinearClamp : register(s0);

float32_t4 Sample(float32_t2 uv)
{
    return gSource.SampleLevel(gLinearClamp, uv, 0.0f);
}

// 13 か所を読んで半分の大きさにする (Jimenez / Call of Duty の方式。チラつきにくい)
float32_t3 Downsample13(float32_t2 uv, float32_t2 texel)
{
    float32_t3 a = Sample(uv + texel * float32_t2(-1.0f, -1.0f)).rgb;
    float32_t3 b = Sample(uv + texel * float32_t2(0.0f, -1.0f)).rgb;
    float32_t3 c = Sample(uv + texel * float32_t2(1.0f, -1.0f)).rgb;
    float32_t3 d = Sample(uv + texel * float32_t2(-0.5f, -0.5f)).rgb;
    float32_t3 e = Sample(uv + texel * float32_t2(0.5f, -0.5f)).rgb;
    float32_t3 f = Sample(uv + texel * float32_t2(-1.0f, 0.0f)).rgb;
    float32_t3 g = Sample(uv).rgb;
    float32_t3 h = Sample(uv + texel * float32_t2(1.0f, 0.0f)).rgb;
    float32_t3 i = Sample(uv + texel * float32_t2(-0.5f, 0.5f)).rgb;
    float32_t3 j = Sample(uv + texel * float32_t2(0.5f, 0.5f)).rgb;
    float32_t3 k = Sample(uv + texel * float32_t2(-1.0f, 1.0f)).rgb;
    float32_t3 l = Sample(uv + texel * float32_t2(0.0f, 1.0f)).rgb;
    float32_t3 m = Sample(uv + texel * float32_t2(1.0f, 1.0f)).rgb;
    float32_t3 result = (d + e + i + j) * 0.125f;
    result += (a + b + g + f) * 0.03125f;
    result += (b + c + h + g) * 0.03125f;
    result += (f + g + l + k) * 0.03125f;
    result += (g + h + m + l) * 0.03125f;
    return result;
}
