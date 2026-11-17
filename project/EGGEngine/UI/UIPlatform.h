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
#include <memory>
#include <map>
#include <string>
#include <vector>

#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {
    namespace UIPlatform {

        // UI の基準解像度(エディタの白い枠 = この範囲)
        constexpr float kReferenceWidth = 1280.0f;
        constexpr float kReferenceHeight = 720.0f;
        constexpr uint32_t kInvalidTexture = 0xFFFFFFFFu;

        // 画像の無い UIImage(単色の四角)に使う白いテクスチャ
        constexpr const char* kWhiteTexturePath = "EngineResources/Primitives/white.png";
        // UIImage で選べる画像の拡張子(; 区切り)
        constexpr const char* kImageExtensions = ".png;.jpg;.jpeg;.bmp;.dds";
        // UIText で選べるフォントファイルの拡張子(; 区切り)
        constexpr const char* kFontExtensions = ".ttf;.otf;.ttc";

        // 1 文字ぶんの情報 (CreateTextAtlas が作る)。単位はピクセル
        struct TextGlyph {
            Vector2 cellPos{ 0.0f, 0.0f };      // テクスチャ上の左上
            Vector2 cellSize{ 0.0f, 0.0f };     // テクスチャ上の大きさ (文字の周りに余白を含む)
            Vector2 blockPos{ 0.0f, 0.0f };     // 文字列全体の枠 (左上が 0, 0) の中で、この文字の cell の左上が来る位置
            Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f }; // rich color tag (white = UIText の色をそのまま使う)
            int index = 0;                      // 何文字目か (改行は数えない。空白は数えるが cell は作らない)
        };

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
        // 文字を 1 文字ずつ別々の場所に描いたテクスチャ (文字アトラス) を作る。
        // 文字ごとに動かす (波打つ・1 文字ずつ出る など) ときに使う。並べたときの位置は outGlyphs に入る。
        //   outBlockWidth / outBlockHeight : 文字列全体の枠の大きさ (CreateTextTexture の大きさとほぼ同じ)
        uint32_t CreateTextAtlas(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, std::vector<TextGlyph>& outGlyphs, float& outBlockWidth, float& outBlockHeight);
        // 縁取り付き: outlinePx (ピクセル) だけ文字の形を太らせたテクスチャ (縁取り用) も作って outOutlineHandle に返す。
        //   縁取り用テクスチャは文字のテクスチャと同じ大きさ・同じ配置なので、同じ位置に重ねて描けば縁になる。
        //   outlinePx の分だけ周りの余白も広がる (縁が切れないように)。outlinePx = 0 なら上と同じ (縁取り用は作らない)
        uint32_t CreateTextTexture(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, float& outWidth, float& outHeight, int outlinePx, uint32_t& outOutlineHandle);
        uint32_t CreateTextAtlas(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, std::vector<TextGlyph>& outGlyphs, float& outBlockWidth, float& outBlockHeight,
            int outlinePx, uint32_t& outOutlineHandle, float letterSpacing = 0.0f, float lineSpacing = 0.0f);
        // CreateTextTexture / CreateTextAtlas / CreateTextureRGBA で作ったテクスチャを解放する
        void ReleaseTexture(uint32_t handle);
        // RGBA (1 ピクセル 4 バイト、上の行から) のデータからテクスチャを作る (シーン遷移の形など、コードで作る画像用)
        uint32_t CreateTextureRGBA(const uint8_t* rgba, int width, int height, const std::string& name);

        // ---- フォント ----
        // フォントファイル (.ttf / .otf / .ttc) をこのアプリの中だけで使えるように登録し、フォント名を返す。
        // 同じファイルは 1 回だけ登録する。読めないファイルは空文字。
        // 返ったフォント名を CreateTextTexture / CreateTextAtlas の fontName に渡せば、そのフォントで描ける。
        std::string LoadFontFile(const std::string& path);

        // ---- 文字画像 (フォントファイルを配らずに、文字を画像から描く) ----
        //   パッケージ化のときに、使う文字だけを「フォント・大きさ・太字」ごとに画像にしておき (BakeBitmapFontFace → SaveBitmapFontSet)、
        //   書き出したゲームは resources/FontAtlas/fonts.json があれば、CreateTextTexture / CreateTextAtlas をその画像から作る
        //   (GDI もフォントファイルも使わない)。文字ごとのアニメーション (CreateTextAtlas) もそのまま動く。
        //   エディタでは「文字画像モードで再生」(SetBitmapFontSet) で、同じ描き方を確かめられる
        //   画像に無い文字は □ で描き、Console に警告を出す (GetMissingGlyphs でも一覧を取れる)
        constexpr const char* kBitmapFontFolder = "resources/FontAtlas";
        constexpr const char* kBitmapFontManifest = "resources/FontAtlas/fonts.json";

        // 1 つの「フォント・大きさ・太字」の文字画像。文字のマスは全部同じ大きさ (cellWidth x cellHeight) で、
        //   左上から columns 個ずつ並ぶ。文字はマスの (margin, margin) を左上にして描いてある
        struct BitmapFontFace {
            std::string font;                   // フォント名 (CreateTextTexture の fontName と比べる)
            int pixelSize = 0;
            bool bold = false;
            int lineHeight = 0;                 // 行の高さ (ピクセル)
            int margin = 0;                     // マスの中の余白 (はみ出す部分のため)
            int cellWidth = 0, cellHeight = 0;
            int columns = 1;
            std::vector<uint32_t> codepoints;   // マスの順の文字 (Unicode)
            std::vector<int> advances;          // 文字送り (ピクセル)
            std::vector<uint8_t> coverage;      // 文字の濃さ (0〜255)。imageWidth x imageHeight
            int imageWidth = 0, imageHeight = 0;
            std::vector<uint32_t> notInFont;    // フォントに形が無かった文字 (Windows が別のフォントで代わりに描いた物)
        };
        struct BitmapFontSet {
            std::map<std::string, std::string> fontFiles;   // フォントファイルのパス → フォント名 (書き出したゲームにファイルが無くても名前が分かるように)
            std::vector<BitmapFontFace> faces;
        };
        struct MissingGlyph {
            uint32_t codepoint = 0;
            std::string font;
            int pixelSize = 0;
            std::string text;                   // その文字が出てきた文字列 (どこで使われたか)
        };

        // GDI で文字画像を作る (パッケージ化のとき・エディタのプレビュー。別のスレッドから呼んでもよい)。失敗は false と error
        bool BakeBitmapFontFace(const std::string& fontName, int pixelSize, bool bold, const std::vector<uint32_t>& codepoints,
            BitmapFontFace& out, std::string& error);
        // gameRoot (書き出したゲームのフォルダ) の resources/FontAtlas に、画像と fonts.json を書く
        //   layout : 0 = フォントごとに 1 枚にまとめる / 1 = 1 文字 1 枚 (フォントごとのフォルダに U+XXXX.png) / 2 = 両方
        //   writtenFiles : 書いたファイル (gameRoot からの相対)。別のスレッドから呼んでよい (COM はこの中で用意する)
        bool SaveBitmapFontSet(const BitmapFontSet& set, const std::string& gameRootUtf8, int layout,
            std::vector<std::string>& writtenFiles, std::string& error);
        // 文字画像で描くようにする (nullptr = やめて、今まで通りフォントで描く)。メインのスレッドで呼ぶ
        //   書き出したゲーム (エディタでない exe) は、最初に文字を作るときに kBitmapFontManifest を自動で読む
        void SetBitmapFontSet(std::shared_ptr<const BitmapFontSet> set);
        bool IsBitmapFontActive();
        // 文字の作り方が変わるたびに増える番号 (UIText の作り置きを作り直す合図)
        uint32_t GetTextGeneration();
        // 文字画像に無かった文字 (同じ文字・フォント・大きさは 1 回だけ)。ClearMissingGlyphs で空にする
        std::vector<MissingGlyph> GetMissingGlyphs();
        void ClearMissingGlyphs();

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
        // transition : シーン遷移の名前(空 / "None" = 遷移なし)
        void RequestSceneChange(const std::string& sceneName, const std::string& transition = std::string());
        void RequestSceneRestart(const std::string& transition = std::string());     // 今のシーンを最初からやり直す
        // 選べるシーン遷移の名前(先頭は "None")
        std::vector<std::string> GetTransitionNames();
        void RequestQuit();

    } // namespace UIPlatform
} // namespace EGGEngine
