#pragma once
// ============================================================
// UI コンポーネント(画面に貼り付く 2D の表示とボタン)
//
//   UICanvas : UI のまとまり(ヒエラルキーの「UI」)。UI の部品はこの子として置く
//   UIImage  : 画像(png など)を表示する。画像を指定しなければ単色の四角になる
//   UIText   : 文字を表示する
//   UIButton : マウス / 矢印キーで選べて、押すと決めた動作をするボタン
//
//   ■座標
//     UI は「基準解像度 1280 x 720 のピクセル」で配置する(左上が原点、右が +X、下が +Y)。
//     オブジェクトの Position の X / Y が位置(親からの相対。部品の中心が置かれる)、
//     Rotation の Z が回転(度)、Scale の X / Y が拡大率。
//     エディタの Game View に出る白い枠が画面全体 = ゲーム中に表示される範囲。
//   ■重なり順
//     ヒエラルキーで下にあるものほど手前。子は親の上に描かれる。
//   ■表示 / 非表示
//     オブジェクトの Active を切ると、その子・孫もまとめて消える。
//
//   描画・マウスや矢印キーの判定は SceneObjectManager が行う。ここにあるのは設定値と、ボタンの動作。
// ============================================================
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    // ============================================================
    // UICanvas : UI のまとまり
    //   sortOrder : UICanvas が複数あるときの重なり順(大きいほど手前)
    // ============================================================
    class UICanvasComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { v.Int("sortOrder", sortOrder_); }
        int GetSortOrder() const { return sortOrder_; }

    private:
        int sortOrder_ = 0;
    };

    // ============================================================
    // UIImage : 画像を表示する
    //   texture        : 表示する画像(resources 以下の png / jpg / bmp)。未指定なら color の単色の四角
    //   width / height : 大きさ(ピクセル)。0 以下にすると画像そのものの大きさになる
    //   color          : 画像に掛ける色(白 = そのまま)。A で半透明にできる
    // ============================================================
    class UIImageComponent final : public Component {
    public:
        void Start() override { tint_ = { 1.0f, 1.0f, 1.0f, 1.0f }; }

        void Reflect(PropertyVisitor& v) override;

        const std::string& GetTexture() const { return texture_; }
        void SetTexture(const std::string& path) { texture_ = path; }
        float GetWidth() const { return width_; }
        float GetHeight() const { return height_; }
        void SetSize(float width, float height) { width_ = width; height_ = height; }
        const Vector4& GetColor() const { return color_; }
        void SetColor(const Vector4& color) { color_ = color; }

        // color にさらに掛ける色(Play 中だけの一時的な変化用。ボタンの強調などが使う)
        void SetTint(const Vector4& tint) { tint_ = tint; }
        Vector4 GetDrawColor() const {
            return Vector4{ color_.x * tint_.x, color_.y * tint_.y, color_.z * tint_.z, color_.w * tint_.w };
        }

    private:
        std::string texture_;
        float width_ = 0.0f;
        float height_ = 0.0f;
        Vector4 color_{ 1.0f, 1.0f, 1.0f, 1.0f };

        Vector4 tint_{ 1.0f, 1.0f, 1.0f, 1.0f };     // 実行時の状態
    };

    // ============================================================
    // UIText : 文字を表示する
    //   text     : 表示する文字(改行可)
    //   fontFile : フォントファイル(resources 以下の .ttf / .otf / .ttc)。Project ウィンドウからドラッグでも指定できる。
    //              指定すると font より優先される(ゲームと一緒に配るので、遊ぶ人の PC に無いフォントも使える)
    //   font     : フォント名(PC に入っているもの。例: "Yu Gothic UI", "Meiryo UI", "MS Gothic", "Arial")
    //   fontSize : 文字の高さ(ピクセル)
    //   bold     : 太字
    //   align    : 複数行のときの行揃え
    //   color    : 文字の色
    //
    //   ■文字の出方 (appear)  ※文字が変わるたびに最初から。エディタでは繰り返し再生して見せる
    //     None       : すぐ全部出る
    //     Typewriter : 1 文字ずつ出る                appearInterval : 1 文字あたりの秒数
    //     FadeIn     : 1 文字ずつ、ふわっと出る
    //     PopIn      : 1 文字ずつ、ぽんと飛び出す
    //     appearLoop : Play 中も繰り返す
    //   ■文字の動き (motion)  ※ずっと続く
    //     None / Wave(波打つ) / Shake(震える) / Bounce(跳ねる) / Pulse(大きさが脈打つ) / Swing(揺れる) / Rainbow(虹色)
    //     motionSpeed    : 速さ(1 = 普通)
    //     motionStrength : 強さ(動きの大きさのピクセル。Pulse / Swing / Rainbow は 10 で普通くらい)
    //   ※appear か motion を使うと、文字を 1 文字ずつ別々に描く(文字数が多いと少し重くなる)
    //   ※大きさは文字の量と fontSize で決まる。文字を変えるたびに画像を作り直すので、
    //     毎フレーム内容が変わる表示(タイマーなど)に使うと重い。
    //   Play 中にコードから文字を変えるときは SetContent を使う。
    // ============================================================
    class UITextComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override;

        const std::string& GetContent() const { return text_; }
        void SetContent(const std::string& text) { text_ = text; }
        const std::string& GetFont() const { return font_; }
        const std::string& GetFontFile() const { return fontFile_; }
        void SetFontFile(const std::string& path) { fontFile_ = path; }
        float GetFontSize() const { return fontSize_; }
        void SetFontSize(float size) { fontSize_ = size; }
        bool IsBold() const { return bold_; }
        // 0 = 左, 1 = 中央, 2 = 右
        int GetAlignIndex() const { return align_ == "Center" ? 1 : (align_ == "Right" ? 2 : 0); }
        const Vector4& GetColor() const { return color_; }
        void SetColor(const Vector4& color) { color_ = color; }

        // ---- 出方 / 動き ----
        enum class Appear { None, Typewriter, FadeIn, PopIn };
        enum class Motion { None, Wave, Shake, Bounce, Pulse, Swing, Rainbow };
        Appear GetAppear() const;
        Motion GetMotion() const;
        void SetAppear(const std::string& name) { appear_ = name; }     // "Typewriter" など
        void SetMotion(const std::string& name) { motion_ = name; }     // "Wave" など
        float GetAppearInterval() const { return (std::max)(appearInterval_, 0.001f); }
        bool IsAppearLoop() const { return appearLoop_; }
        float GetMotionSpeed() const { return motionSpeed_; }
        float GetMotionStrength() const { return motionStrength_; }
        // 1 文字ずつ別々に描く必要があるか
        bool HasEffect() const { return GetAppear() != Appear::None || GetMotion() != Motion::None; }

    private:
        static const std::vector<std::string>& Alignments();
        static const std::vector<std::string>& Appears();
        static const std::vector<std::string>& Motions();

        std::string text_ = "New Text";
        std::string font_ = "Yu Gothic UI";
        float fontSize_ = 36.0f;
        bool bold_ = false;
        std::string align_ = "Center";
        Vector4 color_{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::string fontFile_;
        std::string appear_ = "None";
        float appearInterval_ = 0.05f;
        bool appearLoop_ = false;
        std::string motion_ = "None";
        float motionSpeed_ = 1.0f;
        float motionStrength_ = 8.0f;
    };

    // ============================================================
    // UIButton : 選ぶと強調され、押すと決めた動作をするボタン
    //   ※同じオブジェクトに UIImage か UIText を付けておくこと(その範囲がボタンの当たり判定になる)
    //
    //   選び方
    //     マウス       : 上に乗せると選択、左クリックで決定           (useMouse)
    //     キー / パッド : 矢印キー・十字キーで選択を移動、Enter・A で決定 (useKeys)
    //                     その方向にある一番近いボタンへ移る
    //   selectedOnStart : 開始時(または、このボタンを含む画面が開いたとき)に最初から選ばれている
    //
    //   選ばれている間の見た目
    //     highlightScale : 大きさの倍率(1 = 変えない)        scaleSpeed : 変化の速さ(大きいほど素早い)
    //     highlightColor : 同じオブジェクトの UIImage に掛ける色(白 = 変えない)
    //
    //   押したときの動作 (onClick)
    //     ChangeScene : scene のシーンへ切り替える
    //     Show        : target を表示する(Active にする)。target の中にボタンがあれば、
    //                   操作できるのはその中のボタンだけになる(オプション画面などを開く用)。
    //                   target が非表示になると、選択はこのボタンに戻る
    //     Hide        : target を非表示にする(開いた画面の「戻る」ボタン用)
    //     Toggle      : target の表示 / 非表示を切り替える
    //     Quit        : ゲームを終了する
    //   clickEvent : 押したときに発行するイベント名(空 = 発行しない)。onClick とは別に、常に発行される。
    //                自作コンポーネントの OnEvent や SceneObjectManager::SetEventHandler で受け取れる
    // ============================================================
    class UIButtonComponent final : public Component {
    public:
        void Start() override;

        void Update(float dt) override;

        void Reflect(PropertyVisitor& v) override;

        bool UsesMouse() const { return useMouse_; }
        bool UsesKeys() const { return useKeys_; }
        bool IsSelectedOnStart() const { return selectedOnStart_; }
        bool IsHighlighted() const { return highlighted_; }
        // 選ばれているか(SceneObjectManager が毎フレーム設定する)
        void SetHighlighted(bool highlighted) { highlighted_ = highlighted; }

        // 押されたときの処理(SceneObjectManager から呼ばれる。コードから直接呼んでもよい)
        void Click();

    private:
        static const std::vector<std::string>& Actions();

        void Show(GameObject target);

        bool useMouse_ = true;
        bool useKeys_ = true;
        bool selectedOnStart_ = false;
        float highlightScale_ = 1.15f;
        float scaleSpeed_ = 14.0f;
        Vector4 highlightColor_{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::string action_;
        std::string sceneName_;
        uint32_t targetObjectId_ = 0;
        std::string clickEvent_;

        // 実行時の状態
        Vector3 baseScale_{ 1.0f, 1.0f, 1.0f };
        bool highlighted_ = false;
        float blend_ = 0.0f;
        UIImageComponent* image_ = nullptr;
    };

    inline void RegisterUIComponents() {
        auto& registry = ComponentRegistry::Get();
        registry.Register<UICanvasComponent>("UICanvas");
        registry.Register<UIImageComponent>("UIImage");
        registry.Register<UITextComponent>("UIText");
        registry.Register<UIButtonComponent>("UIButton");
    }

} // namespace EGGEngine
