// ============================================================
// UINeonLine : ネオンのように光る線 (UI の上に、折れ線を 1 枚の四角で描く)
//   四角の中の各ピクセルで、折れ線までの距離を測り、
//   芯 (細くて明るい) + 光のにじみ (距離で弱くなる) を足して色にする
//   座標はすべて「四角の左上を原点にした、画面のピクセル」
// ============================================================
#define NEON_MAX_POINTS 128

cbuffer NeonLine : register(b0)
{
    float4 gRect;       // xy = 四角の左上 (画面のピクセル)、zw = 大きさ
    float4 gScreen;     // xy = 画面の大きさ、z = 点の数、w = 時間 (秒)
    float4 gCoreColor;  // rgb = 芯の色 (リニア)、a = 芯の強さ
    float4 gGlowColor;  // rgb = にじみの色 (リニア)、a = にじみの強さ
    float4 gWidths;     // x = 芯の太さ、y = にじみの広がり (ピクセル)、z = 左端で薄くする幅、w = 右端で薄くする幅 (ピクセル)
    float4 gHead;       // x = 先頭の x (ピクセル)、y = 先頭の光の半径、z = 先頭の明るさ、w = 不透明度 (全体)
    float4 gLineX;      // x = 線の左端の x、y = 線の右端の x (薄くするのはこの間で)
    float4 gPoints[NEON_MAX_POINTS / 2];   // xy = 点 2k、zw = 点 2k + 1
};

struct NeonVSOutput
{
    float4 position : SV_POSITION;
    float2 local : TEXCOORD0;   // 四角の中のピクセル
};
