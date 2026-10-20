// スカイボックス (背景に環境マップを描く) の VS → PS
struct SkyboxVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 ndc : TEXCOORD0;     // 画面上の位置 (-1〜1)
};
