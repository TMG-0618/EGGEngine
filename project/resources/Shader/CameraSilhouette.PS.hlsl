#include "Object3d.hlsli"

// 追う相手のシルエット : 物に隠れている所だけを、決めた色で描く (CameraSilhouette)
//   奥行きの比べ方 (隠れている所だけ) と、相手自身が見えている所を除くのはパイプライン (ステンシル) が行う
struct SilhouetteColor
{
    float32_t4 color;
};
ConstantBuffer<SilhouetteColor> gSilhouette : register(b0);

float32_t4 main(VertexShaderOutput input) : SV_TARGET
{
    // 陰影は付けない : 形だけを、1 枚の紙のように同じ色で
    return gSilhouette.color;
}
