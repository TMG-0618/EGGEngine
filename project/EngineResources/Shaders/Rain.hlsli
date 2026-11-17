// ============================================================
// Rain : 雨粒 (RainRenderer)。C++ の RainConstants (RainRenderer.h) と同じ並び
//   頂点バッファは使わない。雨粒 1 つ = 四角形 1 枚 (6 頂点) を、雨粒の数だけインスタンスで描く。
//   雨粒の位置は、雨粒の番号 (SV_InstanceID) と時間から、頂点シェーダーで決める (CPU では動かさない)
// ============================================================
#ifndef RAIN_HLSLI
#define RAIN_HLSLI

struct RainConstants
{
    float32_t4x4 viewProjection;
    float32_t3 cameraPosition;
    float32_t time;             // 秒
    float32_t3 center;          // 雨を降らせる箱の真ん中 (ワールド)
    float32_t fallSpeed;        // 落ちる速さ (m/秒)
    float32_t3 areaSize;        // 箱の大きさ (幅・高さ・奥行き)
    float32_t dropLength;       // 雨粒の線の長さ (m)
    float32_t3 wind;            // 風 (m/秒。横に流れる)
    float32_t dropWidth;        // 雨粒の線の太さ (m)
    float32_t4 color;           // 色 (a = 濃さ)
    uint32_t dropCount;
    float32_t nearFade;         // カメラにこれより近い雨粒は薄くする (m)
    float32_t brightness;
    float32_t padding;
};

ConstantBuffer<RainConstants> gRain : register(b0);

struct RainVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 local : TEXCOORD0;   // x : 横 (-1〜1)、y : 後ろ 0 〜 先 1
    float32_t fade : TEXCOORD1;
};

#endif
