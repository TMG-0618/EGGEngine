#pragma once
// ============================================================
// UIPlatform : UI(UIComponents.h / SceneObjectManager の UI 部分)が、
//              Windows・DirectX・エディタに触る必要のある処理をまとめた窓口
//
//   UI の座標は「基準解像度 1280 x 720 のピクセル」で統一する(左上が原点、右が +X、下が +Y)。
//   ウィンドウの大きさが変わっても、同じ配置のまま拡大縮小して表示される。
// ============================================================
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "EGGEngine/Math/Vector/Vector2/Vector2.h"

namespace EGGEngine {
    namespace UIPlatform {

        // UI の基準解像度(エディタの白い枠 = この範囲)
        constexpr float kReferenceWidth = 1280.0f;
        constexpr float kReferenceHeight = 720.0f;
        constexpr uint32_t kInvalidTexture = 0xFFFFFFFFu;

        // 画像の無い UIImage(単色の四角)に使う白いテクスチャ
        constexpr const char* kWhiteTexturePath = "resources/primitives/white.png";
        // UIImage で選べる画像の拡張子(; 区切り)
        constexpr const char* kImageExtensions = ".png;.jpg;.jpeg;.bmp";

        // ---- 入力 ----
        // マウスの位置(基準解像度のピクセル)。ゲーム画面の外にあるときは false。
        // エディタ表示中は Game View の中の位置に換算される。
        bool GetPointerPosition(Vector2& out);

        // ---- テクスチャ ----
        // ※作成 / 読み込みは描画コマンドを積む前(Update 中)に呼ぶこと
        // 画像ファイルを読み込む(同じパスは使い回し)。無い / 対応外のファイルは false。
        bool LoadTexture(const std::string& path, uint32_t& outHandle, float& outWidth, float& outHeight);
        // 文字列を描いたテクスチャを作る(白い文字 + αに形。色は描画時に掛ける)。失敗時は kInvalidTexture。
        //   align : 複数行のときの行揃え(0 = 左, 1 = 中央, 2 = 右)
        uint32_t CreateTextTexture(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, float& outWidth, float& outHeight);
        // CreateTextTexture で作ったテクスチャを解放する
        void ReleaseTexture(uint32_t handle);

        // ---- 描画 ----
        // 画面(バックバッファ)の大きさ。Sprite に渡す座標は この大きさ / 基準解像度 を掛けたもの
        void GetScreenSize(float& outWidth, float& outHeight);
        // スプライトを αブレンドで描く準備 / 後始末(Sprite::Draw の前後で呼ぶ)
        void BeginDraw();
        void EndDraw();
        // 「シーンの描画が全部終わった後」に実行したい描画を予約する / まとめて実行する。
        // Flush は EGGEngine::Run が、シーンの Draw の直後に呼ぶ。
        void QueueDraw(std::function<void()> draw);
        void FlushDrawQueue();

        // ---- アプリ ----
        std::vector<std::string> GetSceneNames();
        void RequestSceneChange(const std::string& sceneName);
        void RequestQuit();

    } // namespace UIPlatform
} // namespace EGGEngine
