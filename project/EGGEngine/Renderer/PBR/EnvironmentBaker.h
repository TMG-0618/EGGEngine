#pragma once
// ============================================================
// EnvironmentBaker : IBL (映り込み・環境光) の計算 (CPU)
//
//   空の絵 (正距円筒図法 = 横 2 : 縦 1 のパノラマ画像。HDRI や、手続き生成の空) から、
//     ・映り込み用のキューブマップ (ミップごとに粗さを上げてぼかしたもの = プリフィルタ済み)
//     ・拡散光 (環境光) 用の球面調和関数 (SH) の係数 9 個
//   を作る。D3D12 には依存しない (別スレッドで計算し、GPU への転送は Environment が行う)。
//
//   向きの決まり (エンジンの座標系 : 左手系、+Y が上、+Z が奥)
//     ・パノラマの横方向 u : 0.5 が +Z (奥)、0.75 が +X (右)。縦方向 v : 0 が真上、1 が真下
//     ・キューブマップの面の順番と向きは D3D の決まり (+X, -X, +Y, -Y, +Z, -Z)
// ============================================================
#include <atomic>
#include <cstdint>
#include <vector>

namespace EGGEngine::IBL {

    // RGB の浮動小数点画像 (明るさ 1 を超えてよい = HDR)
    struct FloatImage {
        int width = 0;
        int height = 0;
        std::vector<float> rgb;     // 1 ピクセル 3 個 (R, G, B)。左上から右へ、上から下へ

        bool Empty() const { return width <= 0 || height <= 0; }
        void Resize(int w, int h) { width = w; height = h; rgb.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 3, 0.0f); }
        float* At(int x, int y) { return &rgb[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3]; }
        const float* At(int x, int y) const { return &rgb[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3]; }
    };

    // 手続き生成の空 (色はすべてリニア)
    struct ProceduralSky {
        float zenith[3] = { 0.10f, 0.20f, 0.45f };     // 真上の空の色
        float horizon[3] = { 0.55f, 0.60f, 0.66f };    // 地平線の色
        float ground[3] = { 0.12f, 0.11f, 0.10f };     // 地面 (下半分) の色
        bool sun = true;                                // 太陽を空に描くか (金属に太陽が映る)
        float sunDirection[3] = { 0.3f, 0.6f, 0.4f };   // 太陽のある向き (ワールド。正規化しなくてよい)
        float sunColor[3] = { 1.0f, 0.95f, 0.85f };     // 太陽の色
        float sunIntensity = 20.0f;                     // 太陽の円盤の明るさ
        float sunSize = 1.5f;                           // 太陽の見かけの半径 (度)
    };

    // パノラマ画像 (正距円筒図法) に、手続き生成の空を描く
    FloatImage RenderProceduralSky(const ProceduralSky& sky, int width = 512, int height = 256);

    // 大きすぎるパノラマを縮める (横幅が maxWidth 以下になるまで半分にする。2x2 の平均)
    void ShrinkToWidth(FloatImage& image, int maxWidth);

    // 焼いた結果
    struct BakeResult {
        struct Level {
            int size = 0;                       // 1 辺のピクセル数
            std::vector<uint16_t> rgbaHalf;     // 6 面ぶん (面の順に size*size*4 個ずつ)。半精度浮動小数点の RGBA
        };
        std::vector<Level> levels;              // [0] = 鏡のようなツルツル (粗さ 0) … 最後 = 粗さ 1
        float sh[9][3] = {};                    // 拡散光 (放射照度 / π) の SH 係数。シェーダの EvaluateSH で使う
        bool cancelled = false;
    };

    /// <summary>
    /// パノラマ画像から映り込み用キューブマップ (baseSize、mipCount 段) と SH を作る。
    /// cancel が true になったら途中でやめる (結果の cancelled = true)。threads = 0 で CPU の数に合わせる
    /// </summary>
    BakeResult Bake(const FloatImage& panorama, int baseSize, int mipCount, const std::atomic<bool>* cancel = nullptr, int threads = 0);

    // ---- 共通の小物 (テストでも使う) ----
    // キューブマップの面 face の、テクセル (x, y) の中心の向き (正規化済み)
    void CubeTexelDirection(int face, int x, int y, int size, float out[3]);
    // 向き → パノラマの UV (0〜1)
    void DirectionToPanoramaUV(const float dir[3], float& u, float& v);
    uint16_t FloatToHalf(float value);
    float HalfToFloat(uint16_t value);

} // namespace EGGEngine::IBL
