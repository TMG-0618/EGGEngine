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

        void Reflect(PropertyVisitor& v) override {
            v.Asset("texture", texture_, UIPlatform::kImageExtensions);
            v.Float("width", width_, 1.0f);
            v.Float("height", height_, 1.0f);
            v.Color("color", color_);
        }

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
    //   font     : フォント名(PC に入っているもの。例: "Yu Gothic UI", "Meiryo UI", "MS Gothic", "Arial")
    //   fontSize : 文字の高さ(ピクセル)
    //   bold     : 太字
    //   align    : 複数行のときの行揃え
    //   color    : 文字の色
    //   ※大きさは文字の量と fontSize で決まる。文字を変えるたびに画像を作り直すので、
    //     毎フレーム内容が変わる表示(タイマーなど)に使うと重い。
    //   Play 中にコードから文字を変えるときは SetContent を使う。
    // ============================================================
    class UITextComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override {
            v.Text("text", text_);
            v.String("font", font_);
            v.Float("fontSize", fontSize_, 0.5f);
            v.Bool("bold", bold_);
            v.Choice("align", align_, Alignments());
            v.Color("color", color_);
        }

        const std::string& GetContent() const { return text_; }
        void SetContent(const std::string& text) { text_ = text; }
        const std::string& GetFont() const { return font_; }
        float GetFontSize() const { return fontSize_; }
        void SetFontSize(float size) { fontSize_ = size; }
        bool IsBold() const { return bold_; }
        // 0 = 左, 1 = 中央, 2 = 右
        int GetAlignIndex() const { return align_ == "Center" ? 1 : (align_ == "Right" ? 2 : 0); }
        const Vector4& GetColor() const { return color_; }
        void SetColor(const Vector4& color) { color_ = color; }

    private:
        static const std::vector<std::string>& Alignments() {
            static const std::vector<std::string> a = { "Left", "Center", "Right" };
            return a;
        }

        std::string text_ = "New Text";
        std::string font_ = "Yu Gothic UI";
        float fontSize_ = 36.0f;
        bool bold_ = false;
        std::string align_ = "Center";
        Vector4 color_{ 1.0f, 1.0f, 1.0f, 1.0f };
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
        void Start() override {
            baseScale_ = owner.GetScale();
            highlighted_ = false;
            blend_ = 0.0f;
            image_ = nullptr;
            for (Component* c : siblings) {
                if (auto* image = dynamic_cast<UIImageComponent*>(c)) { image_ = image; break; }
            }
        }

        void Update(float dt) override {
            // 選ばれている度合い(0〜1)を目標へなめらかに近づけ、それを大きさと色に反映する
            const float target = highlighted_ ? 1.0f : 0.0f;
            const float step = 1.0f - std::exp(-(std::max)(0.0f, scaleSpeed_) * (std::max)(0.0f, dt));
            blend_ += (target - blend_) * step;
            if (std::fabs(target - blend_) < 0.001f) blend_ = target;

            const float scale = 1.0f + (highlightScale_ - 1.0f) * blend_;
            owner.SetScale(Vector3{ baseScale_.x * scale, baseScale_.y * scale, baseScale_.z });
            if (image_) {
                image_->SetTint(Vector4{
                    1.0f + (highlightColor_.x - 1.0f) * blend_, 1.0f + (highlightColor_.y - 1.0f) * blend_,
                    1.0f + (highlightColor_.z - 1.0f) * blend_, 1.0f + (highlightColor_.w - 1.0f) * blend_ });
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.Bool("useMouse", useMouse_);
            v.Bool("useKeys", useKeys_);
            v.Bool("selectedOnStart", selectedOnStart_);
            v.Float("highlightScale", highlightScale_, 0.01f);
            v.Float("scaleSpeed", scaleSpeed_, 0.1f);
            v.Color("highlightColor", highlightColor_);
            v.Choice("onClick", action_, Actions());
            v.Choice("scene", sceneName_, UIPlatform::GetSceneNames());
            v.ObjectRef("target", targetObjectId_);
            v.String("clickEvent", clickEvent_);
        }

        bool UsesMouse() const { return useMouse_; }
        bool UsesKeys() const { return useKeys_; }
        bool IsSelectedOnStart() const { return selectedOnStart_; }
        bool IsHighlighted() const { return highlighted_; }
        // 選ばれているか(SceneObjectManager が毎フレーム設定する)
        void SetHighlighted(bool highlighted) { highlighted_ = highlighted; }

        // 押されたときの処理(SceneObjectManager から呼ばれる。コードから直接呼んでもよい)
        void Click() {
            Raise(clickEvent_);
            GameObject target = owner.WithId(targetObjectId_);
            if (action_ == "ChangeScene") {
                if (!sceneName_.empty()) UIPlatform::RequestSceneChange(sceneName_);
            } else if (action_ == "Show") {
                Show(target);
            } else if (action_ == "Hide") {
                target.SetActive(false);
            } else if (action_ == "Toggle") {
                if (target.IsActive()) target.SetActive(false);
                else Show(target);
            } else if (action_ == "Quit") {
                UIPlatform::RequestQuit();
            }
        }

    private:
        static const std::vector<std::string>& Actions() {
            static const std::vector<std::string> a = { "ChangeScene", "Show", "Hide", "Toggle", "Quit" };
            return a;
        }

        void Show(GameObject target) {
            if (!target.IsValid()) return;
            target.SetActive(true);
            if (events) events->FocusUI(target.GetId(), owner.GetId());
        }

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
