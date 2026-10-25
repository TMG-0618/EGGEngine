#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/UI/UIValue.h"
#include <cstdio>

namespace EGGEngine {

    void UIImageComponent::Reflect(PropertyVisitor& v) {
        v.Asset("texture", texture_, UIPlatform::kImageExtensions);
        v.Float("width", width_, 1.0f);
        v.Float("height", height_, 1.0f);
        v.Color("color", color_);
    }

    void UITextComponent::Reflect(PropertyVisitor& v) {
        v.Text("text", text_);
        const std::vector<UIValue::FormatSpec> specs = UIValue::ParseFormat(text_);
        if (!specs.empty()) {
            if (dataNames_.size() < specs.size()) dataNames_.resize(specs.size());
            const std::vector<std::string> names = UIValue::Names();
            if (names.empty()) v.Label("(no values yet: register EGGEngine::UIValue::Data in code)");
            for (size_t i = 0; i < specs.size(); ++i) {
                char key[16];
                std::snprintf(key, sizeof(key), "data%d", static_cast<int>(i + 1));
                const std::string label = std::string(key) + " : " + specs[i].spec;
                v.Label(label.c_str());
                v.Choice(key, dataNames_[i], names);
            }
            const std::string preview = "-> " + GetDisplayText();
            v.Label(preview.c_str());
        }
        v.Asset("fontFile", fontFile_, UIPlatform::kFontExtensions);
        v.String("font", font_);
        v.Float("fontSize", fontSize_, 0.5f);
        v.Bool("bold", bold_);
        v.Choice("align", align_, Alignments());
        v.Color("color", color_);
        // 縁取り: 太さ (ピクセル。0 = なし) と色
        v.Float("outline", outline_, 0.1f);
        v.Color("outlineColor", outlineColor_);
        // 影: 文字 (+ 縁取り) の形を、ずらして後ろに描く。ずらす量はピクセル (右・下が +)
        v.Bool("shadow", shadow_);
        v.Color("shadowColor", shadowColor_);
        v.Float("shadowOffsetX", shadowOffsetX_, 0.1f);
        v.Float("shadowOffsetY", shadowOffsetY_, 0.1f);
        v.Choice("appear", appear_, Appears());
        v.Float("appearInterval", appearInterval_, 0.005f);
        v.Bool("appearLoop", appearLoop_);
        v.Choice("motion", motion_, Motions());
        v.Float("motionSpeed", motionSpeed_, 0.05f);
        v.Float("motionStrength", motionStrength_, 0.1f);
        v.String("bindEvent", bindEvent_);
        v.String("bindFormat", bindFormat_);
    }

    std::string UITextComponent::GetDisplayText() const {
        return UIValue::Format(text_, dataNames_);
    }

    void UITextComponent::OnEvent(const std::string& name, GameObject /*sender*/) {
        if (bindEvent_.empty()) return;
        // "<bindEvent>:<値>" の形だけを受け取る
        if (name.size() <= bindEvent_.size() || name.compare(0, bindEvent_.size(), bindEvent_) != 0 || name[bindEvent_.size()] != ':') return;
        const std::string value = name.substr(bindEvent_.size() + 1);
        std::string text = bindFormat_.empty() ? std::string("{0}") : bindFormat_;
        for (size_t at = text.find("{0}"); at != std::string::npos; at = text.find("{0}", at + value.size())) {
            text.replace(at, 3, value);
        }
        text_ = text;
    }

    const std::vector<std::string>& UITextComponent::Alignments() {
        static const std::vector<std::string> a = { "Left", "Center", "Right" };
        return a;
    }

    const std::vector<std::string>& UITextComponent::Appears() {
        static const std::vector<std::string> a = { "None", "Typewriter", "FadeIn", "PopIn" };
        return a;
    }

    const std::vector<std::string>& UITextComponent::Motions() {
        static const std::vector<std::string> m = { "None", "Wave", "Shake", "Bounce", "Pulse", "Swing", "Rainbow" };
        return m;
    }

    UITextComponent::Appear UITextComponent::GetAppear() const {
        const auto& names = Appears();
        for (size_t i = 0; i < names.size(); ++i) if (names[i] == appear_) return static_cast<Appear>(i);
        return Appear::None;
    }

    UITextComponent::Motion UITextComponent::GetMotion() const {
        const auto& names = Motions();
        for (size_t i = 0; i < names.size(); ++i) if (names[i] == motion_) return static_cast<Motion>(i);
        return Motion::None;
    }

    void UIButtonComponent::Start() {
        baseScale_ = owner.GetScale();
        highlighted_ = false;
        blend_ = 0.0f;
        image_ = nullptr;
        for (Component* c : siblings) {
            if (auto* image = dynamic_cast<UIImageComponent*>(c)) { image_ = image; break; }
        }
    }

    void UIButtonComponent::Update(float dt) {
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

    void UIButtonComponent::Reflect(PropertyVisitor& v) {
        v.Bool("useMouse", useMouse_);
        v.Bool("useKeys", useKeys_);
        v.Bool("useWASD", useWASD_);
        v.Bool("useStick", useStick_);
        // 決定するキー / パッドのボタン(None = 使わない)
        v.Key("submitKey", submitKey_);
        v.Key("submitKey2", submitKey2_);
        v.Choice("submitPad", submitPad_, PadButtons());
        // 上下左右を押したときに移る先(空 = 自動: その方向にある一番近いボタン)
        v.ObjectRef("navUp", navUp_);
        v.ObjectRef("navDown", navDown_);
        v.ObjectRef("navLeft", navLeft_);
        v.ObjectRef("navRight", navRight_);
        v.Bool("selectedOnStart", selectedOnStart_);
        v.Float("highlightScale", highlightScale_, 0.01f);
        v.Float("scaleSpeed", scaleSpeed_, 0.1f);
        v.Color("highlightColor", highlightColor_);
        v.Choice("onClick", action_, Actions());
        v.Choice("scene", sceneName_, UIPlatform::GetSceneNames());
        // ChangeScene / Restart のときのシーン遷移(エディタの Scene Transition で作る。None = 遷移なし)
        v.Choice("transition", transition_, UIPlatform::GetTransitionNames());
        v.ObjectRef("target", targetObjectId_);
        v.String("clickEvent", clickEvent_);
    }

    UIButtonComponent::UIButtonComponent() : submitKey_(DIK_RETURN) {}

    const std::vector<std::string>& UIButtonComponent::PadButtons() {
        static const std::vector<std::string> b = { "None", "A", "B", "X", "Y", "Start", "Back", "LB", "RB", "LeftThumb", "RightThumb" };
        return b;
    }

    bool UIButtonComponent::IsSubmitTriggered() const {
        Input* input = Input::GetInstance();
        if (submitKey_ != 0 && input->IsKeyTriggered(submitKey_)) return true;
        if (submitKey2_ != 0 && input->IsKeyTriggered(submitKey2_)) return true;
        static const struct { const char* name; Input::GamePadButton button; } kPad[] = {
            { "A", Input::GamePadButton::A }, { "B", Input::GamePadButton::B },
            { "X", Input::GamePadButton::X }, { "Y", Input::GamePadButton::Y },
            { "Start", Input::GamePadButton::Start }, { "Back", Input::GamePadButton::Back },
            { "LB", Input::GamePadButton::LeftShoulder }, { "RB", Input::GamePadButton::RightShoulder },
            { "LeftThumb", Input::GamePadButton::LeftThumb }, { "RightThumb", Input::GamePadButton::RightThumb },
        };
        for (const auto& p : kPad) {
            if (submitPad_ == p.name) return input->IsGamePadButtonTriggered(p.button);
        }
        return false;
    }

    bool UIButtonComponent::IsDefaultSubmitTriggered() {
        Input* input = Input::GetInstance();
        return input->IsKeyTriggered(DIK_RETURN) || input->IsGamePadButtonTriggered(Input::GamePadButton::A);
    }

    void UIButtonComponent::Click() {
        Raise(clickEvent_);
        GameObject target = owner.WithId(targetObjectId_);
        if (action_ == "ChangeScene") {
            if (!sceneName_.empty()) UIPlatform::RequestSceneChange(sceneName_, transition_);
        } else if (action_ == "Show") {
            Show(target);
        } else if (action_ == "Hide") {
            target.SetActive(false);
        } else if (action_ == "Toggle") {
            if (target.IsActive()) target.SetActive(false);
            else Show(target);
        } else if (action_ == "CloseScreen") {
            // 親を辿って、最初に見つかった画面(UIScreen)を閉じる
            for (GameObject o = owner; o.IsValid(); o = o.GetParent()) {
                if (auto* screen = FindComponent<UIScreenComponent>(o)) { screen->Close(); break; }
            }
        } else if (action_ == "Restart") {
            UIPlatform::RequestSceneRestart(transition_);
        } else if (action_ == "Quit") {
            UIPlatform::RequestQuit();
        }
    }

    const std::vector<std::string>& UIButtonComponent::Actions() {
        static const std::vector<std::string> a = { "ChangeScene", "Show", "Hide", "Toggle", "CloseScreen", "Restart", "Quit" };
        return a;
    }

    void UIButtonComponent::Show(GameObject target) {
        if (!target.IsValid()) return;
        target.SetActive(true);
        if (events) events->FocusUI(target.GetId(), owner.GetId());
    }

    // ============================================================
    // UIScreen
    // ============================================================
    void UIScreenComponent::Start() {
        // 開始時に閉じておく(エディタでは Active のまま編集できるように、閉じるのは Play 開始時)
        if (!startOpen_) owner.SetActive(false);
        else if (focusButtons_ && events) events->FocusUI(owner.GetId(), 0);
    }

    void UIScreenComponent::Update(float /*dt*/) {
        Input* input = Input::GetInstance();
        const bool keyPressed = toggleKey_ != 0 && input->IsKeyTriggered(toggleKey_);
        const bool padPressed = toggleWithStart_ && input->IsGamePadButtonTriggered(Input::GamePadButton::Start);
        if (!keyPressed && !padPressed) return;

        if (IsOpen()) {
            Close();
            return;
        }
        // 別のポーズ画面で止まっている間は、同じキーで重ねて開かない(そのキーは開いている方を閉じるのに使う)
        if (IsGamePaused()) return;
        Open();
    }

    void UIScreenComponent::Open() {
        owner.SetActive(true);
        if (focusButtons_ && events) events->FocusUI(owner.GetId(), 0);
    }

    void UIScreenComponent::Close() {
        owner.SetActive(false);
    }

    void UIScreenComponent::Reflect(PropertyVisitor& v) {
        v.Choice("mode", mode_, Modes());
        v.Bool("startOpen", startOpen_);
        v.Key("toggleKey", toggleKey_);
        v.Bool("toggleWithStart", toggleWithStart_);
        v.Bool("focusButtons", focusButtons_);
        v.Color("backdrop", backdrop_);
    }

    const std::vector<std::string>& UIScreenComponent::Modes() {
        static const std::vector<std::string> m = { "Pause", "Overlay" };
        return m;
    }

} // namespace EGGEngine
