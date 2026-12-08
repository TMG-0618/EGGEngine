#pragma once
// ============================================================
// UI コンポーネント(画面に貼り付く 2D の表示とボタン)
//
//   UICanvas : UI のまとまり(ヒエラルキーの「UI」)。UI の部品はこの子として置く
//   UIImage  : 画像(png など)を表示する。画像を指定しなければ単色の四角になる
//   UIText   : 文字を表示する
//   UIButton : マウス / 矢印キーで選べて、押すと決めた動作をするボタン
//   UIGauge  : 同じオブジェクトの UIImage を、コードで登録した値の割合だけ表示する(体力バーなど)
//   UIScreen : 状況に応じて出したり消したりする画面のまとまり(ポーズメニュー・オプション画面など)
//   UISlider : シークバー(つまみを左右に動かして値を決める)。音量(マスター / BGM / SE)にそのまま繋げられる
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
#include "EGGEngine/UI/UIGauge.h"
#include "EGGEngine/Core/GamePause.h"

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
    //   raycastTarget  : マウスの当たり判定に使うか (Unity の Image.raycastTarget と同じ)。
    //                    true なら、この画像の後ろにあるボタンはマウスで押せない (重なったパネル越しには押せない)。
    //                    ロゴや飾りの画像のように、後ろのボタンを隠したくない物は false にする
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
        bool IsRaycastTarget() const { return raycastTarget_; }
        void SetRaycastTarget(bool value) { raycastTarget_ = value; }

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
        bool raycastTarget_ = true;

        Vector4 tint_{ 1.0f, 1.0f, 1.0f, 1.0f };     // 実行時の状態
    };

    // ============================================================
    // UIGauge : ゲージ(体力バーなど)
    //   同じオブジェクトの UIImage を、「data ÷ max」の割合だけ表示し、残りを切り取る。
    //   max / data に出す値は、コードで EGGEngine::UIGauge::Max / Data を作って登録する(EGGEngine/UI/UIGauge.h)。
    //
    //   max         : 最大値の名前(コードで UIGauge::Max に付けた名前から選ぶ)
    //   data        : 今の値の名前(コードで UIGauge::Data に付けた名前から選ぶ)
    //   direction   : 減っていく向き
    //                   Left  = 右端が左へ縮む(左端が固定。普通の横の体力バー)
    //                   Right = 左端が右へ縮む(右端が固定)
    //                   Up    = 下端が上へ縮む(上端が固定)
    //                   Down  = 上端が下へ縮む(下端が固定。縦のゲージ)
    //   smoothSpeed : 表示が今の値に追いつく速さ(1 秒あたりの割合。0 = すぐ変わる)。
    //                 Play していないシーン(コードで動かしているシーン)でも効く(描く側の SceneObjectManager が動かす)
    //   preview     : 値が見つからないとき(コード側がまだ無いとき)に表示する割合。エディタでの見た目確認用
    //   fillStart / fillEnd : 画像の中で、ゲージが描かれている範囲(減っていく向きに沿った、画像の大きさに対する割合)。
    //                 画像の端に飾りや余白があるとき用。0 のときは何も出さず、それ以外は fillStart〜fillEnd の間で伸び縮みする
    //                 (例 : 幅 640 の画像の 1〜608 ピクセルにバーが描かれているなら 0.0016 / 0.95)。初期値 0 / 1 = 画像全体
    // ============================================================
    class UIGaugeComponent final : public Component {
    public:
        // コードからは UIGaugeComponent::Max / Data としても書ける
        using Max = UIGauge::Max;
        using Data = UIGauge::Data;

        void Reflect(PropertyVisitor& v) override {
            v.Choice("max", maxName_, UIGauge::Names(UIGauge::Kind::Max));
            v.Choice("data", dataName_, UIGauge::Names(UIGauge::Kind::Data));
            v.Choice("direction", direction_, Directions());
            v.Float("smoothSpeed", smoothSpeed_, 0.001f);   // 小さい値(0.01〜0.05)も合わせやすいよう、ドラッグは細かく
            v.Float("preview", preview_, 0.01f);
            v.Float("fillStart", fillStart_, 0.001f);
            v.Float("fillEnd", fillEnd_, 0.001f);
            preview_ = (std::clamp)(preview_, 0.0f, 1.0f);
            fillStart_ = (std::clamp)(fillStart_, 0.0f, 1.0f);
            fillEnd_ = (std::clamp)(fillEnd_, fillStart_, 1.0f);
            smoothSpeed_ = (std::max)(smoothSpeed_, 0.0f);
        }

        // 今の値の割合(0〜1)。smoothSpeed で滑らかにする前の値
        float GetFill() const { return ComputeFill(); }
        float GetSmoothSpeed() const { return smoothSpeed_; }
        // 0 = Left, 1 = Right, 2 = Up, 3 = Down
        int GetDirectionIndex() const {
            const auto& d = Directions();
            const auto it = std::find(d.begin(), d.end(), direction_);
            return it == d.end() ? 0 : static_cast<int>(it - d.begin());
        }

        const std::string& GetMaxName() const { return maxName_; }
        const std::string& GetDataName() const { return dataName_; }
        void SetSources(const std::string& maxName, const std::string& dataName) { maxName_ = maxName; dataName_ = dataName; }

        // max と data が両方見つかったか
        bool HasValues() const {
            float maxValue = 0.0f, dataValue = 0.0f;
            return UIGauge::TryGetValue(UIGauge::Kind::Max, maxName_, maxValue) &&
                UIGauge::TryGetValue(UIGauge::Kind::Data, dataName_, dataValue);
        }

    private:
        static const std::vector<std::string>& Directions() {
            static const std::vector<std::string> d = { "Left", "Right", "Up", "Down" };
            return d;
        }

        float ComputeFill() const {
            float maxValue = 0.0f, dataValue = 0.0f;
            float ratio = preview_;
            if (UIGauge::TryGetValue(UIGauge::Kind::Max, maxName_, maxValue) &&
                UIGauge::TryGetValue(UIGauge::Kind::Data, dataName_, dataValue)) {
                ratio = maxValue > 0.0f ? (std::clamp)(dataValue / maxValue, 0.0f, 1.0f) : 0.0f;
            }
            // 画像の中でゲージが描かれている範囲に直す (0 は 0 のまま = 何も出さない)
            if (ratio <= 0.0f) return 0.0f;
            return fillStart_ + (fillEnd_ - fillStart_) * ratio;
        }

        std::string maxName_;
        std::string dataName_;
        std::string direction_ = "Left";
        float smoothSpeed_ = 0.0f;
        float preview_ = 1.0f;
        float fillStart_ = 0.0f;
        float fillEnd_ = 1.0f;
    };

    // ============================================================
    // UIScreen : 状況に応じて出したり消したりする「画面」(ポーズメニュー・オプション画面・リザルト表示など)
    //   これを付けたオブジェクトと、その子・孫がひとまとまりの画面になる。
    //
    //   mode
    //     Pause   : 開いている間、ゲームが一時停止する(ポーズメニュー)。
    //               UI(ボタンなど)以外のコンポーネントは止まり、コードのシーンは IsGameRunning() が false になる
    //     Overlay : ゲームを止めずに重ねて出す(操作説明・お知らせなど)
    //   startOpen       : ゲーム開始時から開いているか(オフなら、開始時に閉じる)
    //   toggleKey       : このキーで開く / 閉じる(None = キーでは開かない)。ポーズメニューは ESCAPE
    //   toggleWithStart : パッドの START ボタンでも開く / 閉じる
    //   openEvent / closeEvent : 開いた / 閉じたときに発行するイベント名 (空 = 発行しない)。
    //                            PlaySound (when = Event) で開け閉めの音を鳴らす、など
    //   focusButtons    : 開いたとき、操作できるボタンをこの画面の中だけにする(後ろのボタンは押せない)
    //   backdrop        : 開いている間、画面全体に重ねる色(後ろを暗くする。A = 0 で何も重ねない)
    //   openAnimation   : 開いたときの出方
    //     None  : その場にすぐ出る
    //     PopUp : 下からぴょこっと出てくる(少し上へ行き過ぎてから、元の位置に戻る)
    //       popDistance  : どれだけ下から出てくるか(ピクセル。画面の外から出すなら 720 くらい)
    //       popTime      : 出てくるのにかける秒数
    //       popOvershoot : 行き過ぎる強さ(0 = 行き過ぎない。1.7 で 1 割ほど上へ)
    //       closeSpeed   : 閉じるとき、出てきた動きを逆再生する速さ(1.2 = 1.2 倍速)。0 = 逆再生せずにすぐ閉じる
    //     ※このオブジェクト(画面のまとまり)ごと動かす。backdrop は動かさない(すぐ暗くなる)。ポーズ中も動く
    //     ※閉じる動きの間はボタンを押せない。閉じきるまではポーズのまま(Close() を呼んでから少しして閉じる)
    //
    //   closeKey / closePad : 開いているときに、これで閉じる(開くのには使わない)。オプション画面の「戻る」用
    //                         (初期値 None。例 : closeKey = ESCAPE、closePad = B)
    //
    //   閉じる方法 : toggleKey / START / closeKey / closePad、または中のボタン(onClick = CloseScreen)。
    //               ほかの UIButton の Show / Hide / Toggle で target にしても開け閉めできる
    //
    //   エディタでは、startOpen がオフの画面は普段は隠れていて、Hierarchy の「Screens」で
    //   「見る」を押した画面(または選択中の物を含む画面)だけが表示される。
    //   ※オブジェクトの Active はオンのままにしておくこと(開け閉めは UIScreen が行う)
    // ============================================================
    class UIScreenComponent final : public Component {
    public:
        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        bool RunsWhenInactive() const override { return true; }    // 閉じている間もキーを見る
        bool RunsWhenPaused() const override { return true; }

        bool IsPauseMode() const { return mode_ == "Pause"; }
        bool IsStartOpen() const { return startOpen_; }
        const Vector4& GetBackdrop() const { return backdrop_; }
        bool IsOpen() const { return owner.IsActiveInHierarchy(); }
        // 閉じる動き(出てきた動きの逆再生)の途中か
        bool IsClosing() const { return closing_; }

        // コードから開け閉めする
        void Open();
        void Close();

    private:
        static const std::vector<std::string>& Modes();
        static const std::vector<std::string>& OpenAnimations();
        void BeginOpenAnimation();          // 開いた瞬間: 出方の最初の位置に置く
        void UpdateOpenAnimation(float dt);
        void FinishClose();                 // 本当に閉じる(非表示にして、元の位置に戻す)

        std::string mode_ = "Overlay";
        bool startOpen_ = false;
        uint8_t toggleKey_ = 0;
        bool toggleWithStart_ = false;
        uint8_t closeKey_ = 0;
        std::string closePad_ = "None";
        bool focusButtons_ = true;
        Vector4 backdrop_{ 0.0f, 0.0f, 0.0f, 0.0f };
        std::string openAnimation_ = "None";
        float popDistance_ = 720.0f;
        float popTime_ = 0.45f;
        float popOvershoot_ = 1.5f;
        float closeSpeed_ = 1.2f;
        std::string openEvent_;
        std::string closeEvent_;

        // 実行時の状態
        Vector3 basePosition_{};            // 元の位置(Play 開始時)
        float animTime_ = 0.0f;
        bool animating_ = false;
        bool closing_ = false;              // 閉じる動きの途中(終わったら非表示にする)
        bool wasOpen_ = false;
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
    //   ■縁取り / 影
    //     outline       : 縁取りの太さ(ピクセル。0 = なし)    outlineColor : 縁取りの色
    //     shadow        : 影を付ける                          shadowColor  : 影の色(半透明がおすすめ)
    //     shadowOffsetX / shadowOffsetY : 影をずらす量(ピクセル。右・下が +)。縁取りがあれば縁取りごとの形の影になる
    //     ※appear / motion と一緒に使える(縁取り・影も文字と一緒に動く)
    //     letterSpacing : 文字送りに加える間隔(ピクセル)
    //     lineSpacing   : 標準の行送りに加える間隔(ピクセル)
    //     text の一部分だけ色を変える: <color=#RRGGBB>ここだけ色変更</color> (アルファ付き #RRGGBBAA も可)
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
    //   ■イベントで文字を変える (bindEvent / bindFormat)  ※C# スクリプトからも使える
    //     "<bindEvent>:<値>" という名前のイベントが届くと、bindFormat の {0} を値に置き換えた文字にする
    //       例) bindEvent = BossFight.HUD.PlayerHP   bindFormat = HP {0}
    //           → C# で RaiseEvent("BossFight.HUD.PlayerHP:80/100") すると「HP 80/100」
    //     bindFormat が空なら、値をそのまま表示する
    //   ■コードの値を文字に入れる (%d / %.1f / %s など)  ※EGGEngine/UI/UIValue.h
    //     text に printf の書式を書くと、書式 1 つにつき Inspector に data1, data2 … の欄が増える。
    //     そこで、コードで登録した値の名前(UIValue::Data / UIGauge::Data)を選ぶ。表示は毎フレーム最新の値になる
    //       例) text = "SCORE %05d"  data1 = Result Player Score   → 「SCORE 00120」
    //     値が見つからない書式は "--" になる。書式がある text では %% と書くと % が出る
    // ============================================================
    class UITextComponent final : public Component {
    public:
        void Start() override { tint_ = { 1.0f, 1.0f, 1.0f, 1.0f }; }
        void Reflect(PropertyVisitor& v) override;
        void OnEvent(const std::string& name, GameObject sender) override;

        const std::string& GetContent() const { return text_; }
        void SetContent(const std::string& text) { text_ = text; }
        // 実際に画面に出す文字(text の %d などを、data1, data2 … で選んだ値に置き換えたもの)
        std::string GetDisplayText() const;
        // 書式(%d など)ごとに出す値の名前。index は 0 から
        const std::vector<std::string>& GetDataNames() const { return dataNames_; }
        void SetDataName(size_t index, const std::string& name) {
            if (dataNames_.size() <= index) dataNames_.resize(index + 1);
            dataNames_[index] = name;
        }
        const std::string& GetFont() const { return font_; }
        const std::string& GetFontFile() const { return fontFile_; }
        void SetFontFile(const std::string& path) { fontFile_ = path; }
        float GetFontSize() const { return fontSize_; }
        void SetFontSize(float size) { fontSize_ = size; }
        float GetLetterSpacing() const { return letterSpacing_; }
        float GetLineSpacing() const { return lineSpacing_; }
        void SetLetterSpacing(float spacing) { letterSpacing_ = spacing; }
        void SetLineSpacing(float spacing) { lineSpacing_ = spacing; }
        bool IsBold() const { return bold_; }
        // 0 = 左, 1 = 中央, 2 = 右
        int GetAlignIndex() const { return align_ == "Center" ? 1 : (align_ == "Right" ? 2 : 0); }
        const Vector4& GetColor() const { return color_; }
        void SetColor(const Vector4& color) { color_ = color; }
        // color にさらに掛ける色(Play 中だけの一時的な変化用。ボタンの強調などが使う。UIImage と同じ)
        void SetTint(const Vector4& tint) { tint_ = tint; }
        Vector4 GetDrawColor() const {
            return Vector4{ color_.x * tint_.x, color_.y * tint_.y, color_.z * tint_.z, color_.w * tint_.w };
        }

        // ---- 縁取り / 影 ----
        // 縁取りの太さ (ピクセル。0 = 縁取りなし)。文字の周りを outlineColor で囲む
        int GetOutlinePixels() const { return static_cast<int>(std::lround((std::clamp)(outline_, 0.0f, 64.0f))); }
        const Vector4& GetOutlineColor() const { return outlineColor_; }
        void SetOutline(float pixels, const Vector4& color) { outline_ = pixels; outlineColor_ = color; }
        // 影 (文字 + 縁取りの形を、shadowOffset だけずらして shadowColor で後ろに描く)
        bool HasShadow() const { return shadow_; }
        const Vector4& GetShadowColor() const { return shadowColor_; }
        Vector2 GetShadowOffset() const { return { shadowOffsetX_, shadowOffsetY_ }; }
        void SetShadow(bool enabled, const Vector4& color, const Vector2& offset) {
            shadow_ = enabled; shadowColor_ = color; shadowOffsetX_ = offset.x; shadowOffsetY_ = offset.y;
        }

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
        float letterSpacing_ = 0.0f;      // ピクセル。文字送りに加える間隔
        float lineSpacing_ = 0.0f;        // ピクセル。標準の行送りに加える間隔
        bool bold_ = false;
        std::string align_ = "Center";
        Vector4 color_{ 1.0f, 1.0f, 1.0f, 1.0f };
        Vector4 tint_{ 1.0f, 1.0f, 1.0f, 1.0f };     // 実行時の状態(保存しない)
        float outline_ = 0.0f;
        Vector4 outlineColor_{ 0.0f, 0.0f, 0.0f, 1.0f };
        bool shadow_ = false;
        Vector4 shadowColor_{ 0.0f, 0.0f, 0.0f, 0.5f };
        float shadowOffsetX_ = 3.0f;
        float shadowOffsetY_ = 3.0f;
        std::string fontFile_;
        std::string appear_ = "None";
        float appearInterval_ = 0.05f;
        bool appearLoop_ = false;
        std::string motion_ = "None";
        float motionSpeed_ = 1.0f;
        float motionStrength_ = 8.0f;
        std::string bindEvent_;
        std::string bindFormat_;
        std::vector<std::string> dataNames_;    // text の書式ごとに出す値の名前(data1, data2 …)
    };

    // ============================================================
    // UIButton : 選ぶと強調され、押すと決めた動作をするボタン
    //   ※同じオブジェクトに UIImage か UIText を付けておくこと(その範囲がボタンの当たり判定になる)
    //
    //   選び方
    //     マウス       : 上に乗せると選択、左クリックで決定           (useMouse)
    //     キー / パッド : 矢印キー・十字キー・WASD・左スティックで選択を移動、Enter・A で決定 (useKeys)
    //                     押し続けると、少し待ってから連続で移る
    //       useWASD  : WASD でも動かす(ゲーム中に重ねて出す UI で、移動キーとぶつかるならオフ)
    //       useStick : パッドの左スティックでも動かす
    //   決定(キー / パッド)
    //     submitKey / submitKey2 : 決定するキー(初期値 RETURN / None)。None = 使わない
    //     submitPad              : 決定するパッドのボタン(初期値 A。None = パッドでは決定しない)
    //     ※今選ばれているボタンの設定で決まる。マウスの左クリックは useMouse のとき常に決定
    //   移る先(navUp / navDown / navLeft / navRight)
    //     空(自動) : 押した方向にある一番近いボタン(真っすぐ先にあるものを優先)。上下左右どれでも、配置で決まる
    //     指定     : そのボタンへ移る(自動では行けない所へつなぐ、端から反対の端へ回り込む など)
    //     ※エディタでボタンを選ぶと、Game View に移る先が矢印で出る(水色 = 自動 / 黄色 = 指定)
    //   selectedOnStart : 開始時(または、このボタンを含む画面が開いたとき)に最初から選ばれている
    //
    //   選ばれている間の見た目
    //     highlightScale : 大きさの倍率(1 = 変えない)        scaleSpeed : 変化の速さ(大きいほど素早い)
    //     highlightColor : 同じオブジェクトの UIImage と UIText に掛ける色(白 = 変えない)
    //                      (掛け算なので、白い文字・白い画像ならその色になる。黒い文字は変わらない)
    //
    //   押したときの動作 (onClick)
    //     None        : 何もしない(clickEvent だけ出す。タイトルの「はじめる」のように、押したあとをスクリプトで書くとき)
    //     ChangeScene : scene のシーンへ切り替える(transition でシーン遷移を選べる。None = すぐ切り替わる)
    //     Show        : target を表示する(Active にする)。target の中にボタンがあれば、
    //                   操作できるのはその中のボタンだけになる(オプション画面などを開く用)。
    //                   target が非表示になると、選択はこのボタンに戻る
    //     Hide        : target を非表示にする(開いた画面の「戻る」ボタン用)
    //     Toggle      : target の表示 / 非表示を切り替える
    //     CloseScreen : このボタンが入っている画面(UIScreen)を閉じる(ポーズメニューの「再開」など。target 不要)
    //     Restart     : 今のシーンを最初からやり直す(transition も使える)
    //     Quit        : ゲームを終了する
    //     ToggleVibration : パッドの振動のオン / オフを切り替えて保存する (SaveData/InputSettings.json)。
    //                       同じオブジェクトに UIText があれば、その文字を今の設定 (ON / OFF) にする (オプション画面用)
    //     NextDisplayMode / PrevDisplayMode : 画面の大きさを次 / 前へ (16:9 のウィンドウの大きさ → フルスクリーン) 切り替えて保存する
    //                       (SaveData/DisplaySettings.json)。target に UIText があればその文字を、無ければ同じオブジェクトの
    //                       UIText を、今の設定 (「1920 × 1080」「フルスクリーン」) にする (オプション画面の ◀ ▶ 用)
    //   clickEvent : 押したときに発行するイベント名(空 = 発行しない)。onClick とは別に、常に発行される。
    //                自作コンポーネントの OnEvent や SceneObjectManager::SetEventHandler で受け取れる
    // ============================================================
    class UIButtonComponent final : public Component {
    public:
        UIButtonComponent();
        void Start() override;

        void Update(float dt) override;

        void Reflect(PropertyVisitor& v) override;

        bool RunsWhenPaused() const override { return true; }   // ポーズメニューのボタンも動く

        bool UsesMouse() const { return useMouse_; }
        bool UsesKeys() const { return useKeys_; }
        bool UsesWASD() const { return useWASD_; }
        bool UsesStick() const { return useStick_; }
        // このボタンの決定キー / 決定ボタンが、このフレームに押されたか
        bool IsSubmitTriggered() const;
        // 初期設定の決定(Enter / パッドの A)。ボタンが選ばれていないときに使う
        static bool IsDefaultSubmitTriggered();
        // 指定された移る先(0 = 上 / 1 = 下 / 2 = 左 / 3 = 右)。0 なら自動
        uint32_t GetNavigation(int direction) const {
            switch (direction) {
            case 0: return navUp_;
            case 1: return navDown_;
            case 2: return navLeft_;
            case 3: return navRight_;
            default: return 0;
            }
        }
        bool IsSelectedOnStart() const { return selectedOnStart_; }
        bool IsHighlighted() const { return highlighted_; }
        // 選ばれているか(SceneObjectManager が毎フレーム設定する)
        void SetHighlighted(bool highlighted) { highlighted_ = highlighted; }

        // 押されたときの処理(SceneObjectManager から呼ばれる。コードから直接呼んでもよい)
        void Click();

    private:
        static const std::vector<std::string>& Actions();
        static const std::vector<std::string>& PadButtons();

        void Show(GameObject target);
        void ShowDisplayMode();     // 画面の大きさの文字を今の設定に (NextDisplayMode / PrevDisplayMode)

        bool useMouse_ = true;
        bool useKeys_ = true;
        bool useWASD_ = true;
        bool useStick_ = true;
        uint8_t submitKey_ = 0;         // コンストラクタで DIK_RETURN
        uint8_t submitKey2_ = 0;        // None
        std::string submitPad_ = "A";
        uint32_t navUp_ = 0;
        uint32_t navDown_ = 0;
        uint32_t navLeft_ = 0;
        uint32_t navRight_ = 0;
        bool selectedOnStart_ = false;
        float highlightScale_ = 1.15f;
        float scaleSpeed_ = 14.0f;
        Vector4 highlightColor_{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::string action_;
        std::string sceneName_;
        std::string transition_ = "None";
        uint32_t targetObjectId_ = 0;
        std::string clickEvent_;

        // 実行時の状態
        Vector3 baseScale_{ 1.0f, 1.0f, 1.0f };
        bool highlighted_ = false;
        float blend_ = 0.0f;
        UIImageComponent* image_ = nullptr;
        UITextComponent* text_ = nullptr;
    };

    // ============================================================
    // UISlider : シークバー(横のバーの上のつまみを動かして、0〜1 の値を決める)
    //   同じオブジェクトに UIImage(バーの溝。width がバーの長さになる)と UIButton(選べるようにする。onClick は空)を付けて使う。
    //
    //   操作
    //     マウス   : バーをクリック / ドラッグした所の値になる
    //     キー・パッド : このバーが選ばれている間、左右(矢印キー・十字キー・スティック)で step ずつ増減(押し続けると連続)。
    //                    上下は普通のボタンと同じく、ほかの項目へ移る
    //   target : 値をそのまま繋げる先
    //              None   : どこにも繋げない(値はコードから GetValue で使う)
    //              Master / BGM / SE : Audio のマスター音量 / BGM の音量 / SE の音量。開始時に今の音量を読み、
    //                                  動かすとすぐ反映して、ファイル(SaveData/AudioSettings.json)に保存する
    //   value  : target = None のときの最初の値(0〜1)。エディタでの見た目もこの値
    //   step   : キー・パッドで 1 回に動かす量(0.05 = 5%)
    //   fill   : 値の分だけ伸ばす画像(このオブジェクトの子の UIImage。左端をバーの左端に揃えて、幅を バーの長さ × 値 にする)
    //   knob   : つまみ(このオブジェクトの子。X をバーの上の値の位置に動かす)
    //   inset  : バーの両端の、値が動かない余白(ピクセル。つまみがバーからはみ出さないように)
    //   valueText  : 今の値を「80%」のように表示する UIText のオブジェクト(空 = 表示しない)
    //   ※キー・パッドで値を変えたとき・マウスを離したときに "UI.Slider" のイベントを出す(送り主 = このバー。PlaySound で音を鳴らす用)
    // ============================================================
    class UISliderComponent final : public Component {
    public:
        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;
        bool RunsWhenPaused() const override { return true; }   // ポーズメニューの中でも動く

        float GetValue() const { return value_; }
        // 値を変える(target に反映。save = true ならファイルにも保存)
        void SetValue(float value, bool save);
        // キー・パッドで 1 段動かす(direction = -1 / +1)
        void Step(int direction);
        // マウス : バーの上の位置(左端 0 〜 右端 1。inset を除いた範囲)で値を決める。ドラッグ中は保存しない
        void SetFromRatio(float ratio);
        void EndDrag();
        // バーの左端〜右端のうち、値が動く範囲(バーの幅に対する割合)
        float GetInsetRatio() const;

    private:
        static const std::vector<std::string>& Targets();
        float ReadTarget() const;
        void ApplyVisuals();

        std::string target_ = "None";
        float value_ = 1.0f;
        float step_ = 0.05f;
        uint32_t fillId_ = 0;
        uint32_t knobId_ = 0;
        float inset_ = 0.0f;
        uint32_t valueTextId_ = 0;

        // 実行時の状態
        bool dragging_ = false;
        int lastPercent_ = -1;
    };

    // ---- パッドのボタンの名前("A" / "B" / "X" / "Y" / "Start" / "Back" / "LB" / "RB" / "LeftThumb" / "RightThumb" / "Up" / "Down" / "Left" / "Right" / "LT" / "RT") ----
    //   LT / RT はトリガー(半分より深く押したら押したことにする)
    // 選択肢の一覧("None" を含む)
    const std::vector<std::string>& UIPadButtonNames();
    // 名前のボタンが押されているか / 押された瞬間か("None"・空・知らない名前なら false)
    bool IsUIPadButtonDown(const std::string& name);
    bool IsUIPadButtonTriggered(const std::string& name);

    // ============================================================
    // UIInputPrompt : 操作説明の UI(ボタンの絵など)を、入力機器に合わせて出し分け、押されたら縮ませる
    //   同じオブジェクト(か親)に UIImage / UIText を付けて使う。子・孫もまとめて効く
    //
    //   device     : どの入力機器を使っているときに見せるか
    //                  Any      : いつも見せる
    //                  Gamepad  : パッドを使っているとき(最後に触ったのがパッド)
    //                  Keyboard : キーボード・マウスを使っているとき
    //                ※編集中も、今触っている機器で切り替わる(選択中の物は、合っていなくても見せる)
    //   padButton  : このパッドのボタンが押されている間、縮む(None = 縮まない)
    //   key        : このキーが押されている間、縮む(None = 縮まない)
    //   pressScale : 押されている間の大きさ(1 = 縮まない。0.85 なら 85%)
    //
    //   例) パッドの A の絵 : device = Any, padButton = A
    //       キーボード用の説明のまとまり(空のオブジェクト) : device = Keyboard
    //   ※動きは描く側(SceneObjectManager)が行うので、Play していなくても動く
    // ============================================================
    class UIInputPromptComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override {
            v.Choice("device", device_, Devices());
            v.Choice("padButton", padButton_, UIPadButtonNames());
            v.Key("key", key_);
            v.Float("pressScale", pressScale_, 0.01f);
        }
        bool RunsWhenPaused() const override { return true; }

        // 今の入力機器で見せるか
        bool IsShownNow() const;
        // ボタン / キーが押されているか
        bool IsPressed() const;
        float GetPressScale() const { return pressScale_; }

        void SetDevice(const std::string& device) { device_ = device; }        // "Any" / "Gamepad" / "Keyboard"
        void SetPadButton(const std::string& button) { padButton_ = button; }
        void SetKey(uint8_t dikCode) { key_ = dikCode; }

    private:
        static const std::vector<std::string>& Devices() {
            static const std::vector<std::string> d = { "Any", "Gamepad", "Keyboard" };
            return d;
        }
        std::string device_ = "Any";
        std::string padButton_ = "None";
        uint8_t key_ = 0;
        float pressScale_ = 0.85f;
    };

    inline void RegisterUIComponents() {
        auto& registry = ComponentRegistry::Get();
        registry.Register<UICanvasComponent>("UICanvas");
        registry.Register<UIImageComponent>("UIImage");
        registry.Register<UITextComponent>("UIText");
        registry.Register<UIButtonComponent>("UIButton");
        registry.Register<UIGaugeComponent>("UIGauge");
        registry.Register<UIScreenComponent>("UIScreen");
        registry.Register<UISliderComponent>("UISlider");
        registry.Register<UIInputPromptComponent>("UIInputPrompt");
    }

} // namespace EGGEngine
