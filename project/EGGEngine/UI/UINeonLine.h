#pragma once
// ============================================================
// UINeonLine : ネオンのように光る折れ線を、UI の上に描く (シェーダー : EngineResources/Shaders/UINeonLine.*.hlsl)
//
//   折れ線を 1 枚の四角で描き、ピクセルごとに折れ線までの距離から「細く明るい芯」と「にじむ光」を作る。
//   加算 (additive) で重ねると、暗い背景の上でネオン管のように光って見える。
//
//   SceneObjectManager が UINeonLine コンポーネント (UINeonLineComponent) を見つけたら、UI を描く順番の中で Draw を呼ぶ。
//   コードから直接使うときは、UI を描いている最中 (UIPlatform::BeginDraw の後) に Draw を呼ぶ。
//   Draw は自分のルートシグネチャ / パイプラインに切り替えるので、続けてスプライトを描くなら UIPlatform::BeginDraw を呼び直すこと。
// ============================================================
#include <vector>

#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine::UINeonLine {

    constexpr int kMaxPoints = 128;

    struct DrawParams {
        Vector2 topLeft{ 0.0f, 0.0f };          // 線を描く範囲の左上 (基準解像度 1280 x 720 のピクセル)
        Vector2 size{ 0.0f, 0.0f };             // その大きさ
        std::vector<Vector2> points;            // 折れ線の点 (範囲の左上を原点にした、基準解像度のピクセル)。最大 kMaxPoints
        Vector4 coreColor{ 1.0f, 1.0f, 1.0f, 1.0f };    // sRGB。a = 芯の強さ
        Vector4 glowColor{ 0.2f, 0.8f, 1.0f, 1.0f };    // sRGB。a = にじみの強さ
        float coreWidth = 2.0f;                 // 芯の太さ (ピクセル)
        float glowWidth = 6.0f;                 // にじみの広がり (ピクセル)
        float fadeLeft = 0.0f;                  // 左端で薄くする幅 (ピクセル)
        float fadeRight = 0.0f;                 // 右端で薄くする幅 (ピクセル)
        float headRadius = 0.0f;                // 最後の点を光らせる半径 (0 = 光らせない)
        float headBoost = 0.0f;                 // その明るさ
        float opacity = 1.0f;                   // 全体の濃さ
        bool additive = true;                   // true : 加算 (光る) / false : 半透明で重ねる
    };

    // 今のコマンドリストに描く。sx / sy = 画面の大きさ ÷ 基準解像度
    void Draw(const DrawParams& params, float sx, float sy);

    // 終了時 (DirectX を解放する前)
    void Finalize();

} // namespace EGGEngine::UINeonLine
