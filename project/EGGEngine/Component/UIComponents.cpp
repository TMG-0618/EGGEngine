#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Audio/Audio.h"
#include "EGGEngine/UI/UIValue.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include <cstdio>

namespace EGGEngine {

    void UIImageComponent::Reflect(PropertyVisitor& v) {
        v.Asset("texture", texture_, UIPlatform::kImageExtensions);
        v.Float("width", width_, 1.0f);
        v.Float("height", height_, 1.0f);
        v.Color("color", color_);
        v.Bool("raycastTarget", raycastTarget_);
    }

    void UITextComponent::Reflect(PropertyVisitor& v) {
        v.Text("text", text_);
        // text の書式(%d / %.1f / %s など)1 つにつき、何の値を出すかの欄を 1 つ出す(data1, data2 …)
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
        v.Float("letterSpacing", letterSpacing_, 0.25f);
        v.Float("lineSpacing", lineSpacing_, 0.25f);
        v.Label("Rich color: <color=#RRGGBB>text</color>");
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
        text_ = nullptr;
        for (Component* c : siblings) {
            if (!image_) if (auto* image = dynamic_cast<UIImageComponent*>(c)) image_ = image;
            if (!text_) if (auto* text = dynamic_cast<UITextComponent*>(c)) text_ = text;
        }
        // 振動のオン / オフのボタン : 同じオブジェクトの文字を、今の設定 (ON / OFF) にする
        if (action_ == "ToggleVibration" && text_) text_->SetContent(Input::GetInstance()->IsVibrationEnabled() ? "ON" : "OFF");
        // 画面の大きさのボタン : 表示する文字 (target か自分の UIText) を今の設定にする
        if (action_ == "NextDisplayMode" || action_ == "PrevDisplayMode") ShowDisplayMode();
    }

    void UIButtonComponent::ShowDisplayMode() {
        WindowApp* window = WindowApp::GetInstance();
        const std::string name = window->GetDisplayModeName(window->GetDisplayModeIndex());
        UITextComponent* label = nullptr;
        GameObject target = owner.WithId(targetObjectId_);
        if (target.IsValid()) label = FindComponent<UITextComponent>(target);
        if (!label) label = text_;
        if (label) label->SetContent(name);
    }

    void UIButtonComponent::Update(float dt) {
        // 選ばれている度合い(0〜1)を目標へなめらかに近づけ、それを大きさと色に反映する
        const float target = highlighted_ ? 1.0f : 0.0f;
        const float step = 1.0f - std::exp(-(std::max)(0.0f, scaleSpeed_) * (std::max)(0.0f, dt));
        blend_ += (target - blend_) * step;
        if (std::fabs(target - blend_) < 0.001f) blend_ = target;

        const float scale = 1.0f + (highlightScale_ - 1.0f) * blend_;
        owner.SetScale(Vector3{ baseScale_.x * scale, baseScale_.y * scale, baseScale_.z });
        // 色: 同じオブジェクトの画像と文字の両方に掛ける(文字だけのボタンでも色が変わる)
        const Vector4 tint{
            1.0f + (highlightColor_.x - 1.0f) * blend_, 1.0f + (highlightColor_.y - 1.0f) * blend_,
            1.0f + (highlightColor_.z - 1.0f) * blend_, 1.0f + (highlightColor_.w - 1.0f) * blend_ };
        if (image_) image_->SetTint(tint);
        if (text_) text_->SetTint(tint);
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

    // ---- パッドのボタンの名前 ----
    namespace {
        struct PadButtonName { const char* name; Input::GamePadButton button; };
        const PadButtonName kPadButtons[] = {
            { "A", Input::GamePadButton::A }, { "B", Input::GamePadButton::B },
            { "X", Input::GamePadButton::X }, { "Y", Input::GamePadButton::Y },
            { "Start", Input::GamePadButton::Start }, { "Back", Input::GamePadButton::Back },
            { "LB", Input::GamePadButton::LeftShoulder }, { "RB", Input::GamePadButton::RightShoulder },
            { "LeftThumb", Input::GamePadButton::LeftThumb }, { "RightThumb", Input::GamePadButton::RightThumb },
            { "Up", Input::GamePadButton::DPadUp }, { "Down", Input::GamePadButton::DPadDown },
            { "Left", Input::GamePadButton::DPadLeft }, { "Right", Input::GamePadButton::DPadRight },
        };
        const PadButtonName* FindPadButton(const std::string& name) {
            for (const auto& p : kPadButtons) if (name == p.name) return &p;
            return nullptr;
        }
        // トリガー (ボタンではなく押し込む量の入力。半分より深く押したら押したことにする)
        bool IsTriggerName(const std::string& name, bool& right) {
            if (name == "LT") { right = false; return true; }
            if (name == "RT") { right = true; return true; }
            return false;
        }
    }

    const std::vector<std::string>& UIPadButtonNames() {
        static const std::vector<std::string> names = [] {
            std::vector<std::string> list = { "None" };
            for (const auto& p : kPadButtons) list.push_back(p.name);
            list.push_back("LT");
            list.push_back("RT");
            return list;
        }();
        return names;
    }

    bool IsUIPadButtonDown(const std::string& name) {
        bool right = false;
        if (IsTriggerName(name, right)) return Input::GetInstance()->IsTriggerDown(right);
        const PadButtonName* p = FindPadButton(name);
        return p && Input::GetInstance()->IsGamePadButtonDown(p->button);
    }

    bool IsUIPadButtonTriggered(const std::string& name) {
        bool right = false;
        if (IsTriggerName(name, right)) return Input::GetInstance()->IsTriggerTriggered(right);
        const PadButtonName* p = FindPadButton(name);
        return p && Input::GetInstance()->IsGamePadButtonTriggered(p->button);
    }

    // ---- UIInputPrompt ----
    bool UIInputPromptComponent::IsShownNow() const {
        if (device_ == "Gamepad") return Input::GetInstance()->IsUsingGamePad();
        if (device_ == "Keyboard") return !Input::GetInstance()->IsUsingGamePad();
        return true;
    }

    bool UIInputPromptComponent::IsPressed() const {
        if (IsUIPadButtonDown(padButton_)) return true;
        return key_ != 0 && Input::GetInstance()->IsKeyDown(key_);
    }

    const std::vector<std::string>& UIButtonComponent::PadButtons() {
        return UIPadButtonNames();
    }

    bool UIButtonComponent::IsSubmitTriggered() const {
        Input* input = Input::GetInstance();
        if (submitKey_ != 0 && input->IsKeyTriggered(submitKey_)) return true;
        if (submitKey2_ != 0 && input->IsKeyTriggered(submitKey2_)) return true;
        return IsUIPadButtonTriggered(submitPad_);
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
        } else if (action_ == "ToggleVibration") {
            // パッドの振動のオン / オフ (保存する)。同じオブジェクトの文字を ON / OFF に
            Input* input = Input::GetInstance();
            input->SetVibrationEnabled(!input->IsVibrationEnabled());
            if (text_) text_->SetContent(input->IsVibrationEnabled() ? "ON" : "OFF");
        } else if (action_ == "NextDisplayMode" || action_ == "PrevDisplayMode") {
            // 画面の大きさ (16:9 のウィンドウ → フルスクリーン) を順に切り替えて保存する
            WindowApp* window = WindowApp::GetInstance();
            const int count = static_cast<int>(window->GetDisplayModes().size());
            int index = window->GetDisplayModeIndex();
            if (count > 0) {
                if (index < 0) index = 0;
                else index = (index + (action_ == "NextDisplayMode" ? 1 : count - 1)) % count;
                window->SetDisplayModeIndex(index);
            }
            ShowDisplayMode();
        }
    }

    const std::vector<std::string>& UIButtonComponent::Actions() {
        // None : 何もしない(clickEvent だけ出す。押したあとの処理をスクリプトで書くとき)
        static const std::vector<std::string> a = { "None", "ChangeScene", "Show", "Hide", "Toggle", "CloseScreen", "Restart", "Quit", "ToggleVibration", "NextDisplayMode", "PrevDisplayMode" };
        return a;
    }

    void UIButtonComponent::Show(GameObject target) {
        if (!target.IsValid()) return;
        // 先に「閉じたらこのボタンに戻る」を登録してから開く(UIScreen::Open も登録するが、同じ画面は 1 回だけなので)
        if (events) events->FocusUI(target.GetId(), owner.GetId());
        // 画面(UIScreen)なら、開く動き(PopUp など)もさせる
        if (auto* screen = FindComponent<UIScreenComponent>(target)) screen->Open();
        else target.SetActive(true);
    }

    // ============================================================
    // UIScreen
    // ============================================================
    void UIScreenComponent::Start() {
        basePosition_ = owner.GetPosition();
        animating_ = false;
        closing_ = false;
        animTime_ = 0.0f;
        // 開始時に閉じておく(エディタでは Active のまま編集できるように、閉じるのは Play 開始時)
        if (!startOpen_) owner.SetActive(false);
        else if (focusButtons_ && events) events->FocusUI(owner.GetId(), 0);
        wasOpen_ = IsOpen();
    }

    void UIScreenComponent::BeginOpenAnimation() {
        if (openAnimation_ != "PopUp") {
            animating_ = false;
            owner.SetPosition(basePosition_);
            return;
        }
        animating_ = true;
        animTime_ = 0.0f;
        owner.SetPosition(basePosition_ + Vector3{ 0.0f, popDistance_, 0.0f });   // 下に隠れた所から
    }

    void UIScreenComponent::UpdateOpenAnimation(float dt) {
        // ---- 閉じる: 出てきた動きを closeSpeed 倍速で逆再生して、下へ戻ってから非表示にする ----
        if (closing_) {
            if (!IsOpen()) {        // ほかから非表示にされた
                closing_ = false;
                owner.SetPosition(basePosition_);
                wasOpen_ = false;
                return;
            }
            animTime_ -= (std::max)(0.0f, dt) * closeSpeed_;
            const float p = (std::max)(animTime_ / (std::max)(popTime_, 0.01f), 0.0f);
            const float c1 = (std::max)(0.0f, popOvershoot_), c3 = c1 + 1.0f, q = (std::min)(p, 1.0f) - 1.0f;
            const float ease = 1.0f + c3 * q * q * q + c1 * q * q;
            owner.SetPosition(basePosition_ + Vector3{ 0.0f, popDistance_ * (1.0f - ease), 0.0f });
            if (p <= 0.0f) FinishClose();
            return;
        }

        // ほかのボタンの Show / Toggle で開いたときも、開いた瞬間に出方を始める
        const bool open = IsOpen();
        if (open && !wasOpen_ && !animating_) BeginOpenAnimation();
        wasOpen_ = open;
        if (!animating_) return;
        if (!open) {
            animating_ = false;
            owner.SetPosition(basePosition_);
            return;
        }
        animTime_ += (std::max)(0.0f, dt);
        const float p = (std::min)(animTime_ / (std::max)(popTime_, 0.01f), 1.0f);
        // EaseOutBack: 1 を少し越えてから 1 に戻る(= 少し上へ行き過ぎて、元の位置に戻る)
        const float c1 = (std::max)(0.0f, popOvershoot_), c3 = c1 + 1.0f, q = p - 1.0f;
        const float ease = 1.0f + c3 * q * q * q + c1 * q * q;
        owner.SetPosition(basePosition_ + Vector3{ 0.0f, popDistance_ * (1.0f - ease), 0.0f });
        if (p >= 1.0f) {
            animating_ = false;
            owner.SetPosition(basePosition_);
        }
    }

    void UIScreenComponent::Update(float dt) {
        UpdateOpenAnimation(dt);
        if (closing_) return;       // 閉じる動きの間は、開け閉めのキーを見ない
        Input* input = Input::GetInstance();
        const bool keyPressed = toggleKey_ != 0 && input->IsKeyTriggered(toggleKey_);
        const bool padPressed = toggleWithStart_ && input->IsGamePadButtonTriggered(Input::GamePadButton::Start);
        // 閉じるだけのキー / パッドのボタン(戻る)
        if (IsOpen() && ((closeKey_ != 0 && input->IsKeyTriggered(closeKey_)) || IsUIPadButtonTriggered(closePad_))) {
            Close();
            return;
        }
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
        const bool wasOpen = IsOpen() && !closing_;
        closing_ = false;
        owner.SetActive(true);
        if (!wasOpen) BeginOpenAnimation();     // 同じフレームから下に隠れた所に置く(一瞬元の位置に出ないように)
        if (!wasOpen) Raise(openEvent_);        // 開いた(音を鳴らすなど)
        wasOpen_ = true;
        if (focusButtons_ && events) events->FocusUI(owner.GetId(), 0);
    }

    void UIScreenComponent::Close() {
        if (closing_ || !IsOpen()) return;
        Raise(closeEvent_);                     // 閉じた(音を鳴らすなど)
        // PopUp なら、出てきた動きを逆再生してから閉じる(出てくる途中なら、そこから戻る)
        if (openAnimation_ == "PopUp" && closeSpeed_ > 0.0f) {
            if (!animating_) animTime_ = popTime_;
            animating_ = false;
            closing_ = true;       // 閉じる動きの間は、中のボタンを押せない(SceneObjectManager::UpdateUIInput)
            return;
        }
        FinishClose();
    }

    void UIScreenComponent::FinishClose() {
        owner.SetActive(false);
        animating_ = false;
        closing_ = false;
        wasOpen_ = false;
        owner.SetPosition(basePosition_);
    }

    void UIScreenComponent::Reflect(PropertyVisitor& v) {
        v.Choice("mode", mode_, Modes());
        v.Bool("startOpen", startOpen_);
        v.Key("toggleKey", toggleKey_);
        v.Bool("toggleWithStart", toggleWithStart_);
        v.Key("closeKey", closeKey_);
        v.Choice("closePad", closePad_, UIPadButtonNames());
        v.Bool("focusButtons", focusButtons_);
        v.Color("backdrop", backdrop_);
        v.Choice("openAnimation", openAnimation_, OpenAnimations());
        v.Float("popDistance", popDistance_, 1.0f);
        v.Float("popTime", popTime_, 0.01f);
        v.Float("popOvershoot", popOvershoot_, 0.05f);
        v.Float("closeSpeed", closeSpeed_, 0.05f);
        v.String("openEvent", openEvent_);
        v.String("closeEvent", closeEvent_);
    }

    // ============================================================
    // UISlider
    // ============================================================
    const std::vector<std::string>& UISliderComponent::Targets() {
        static const std::vector<std::string> t = { "None", "Master", "BGM", "SE" };
        return t;
    }

    void UISliderComponent::Reflect(PropertyVisitor& v) {
        v.Choice("target", target_, Targets());
        v.Float("value", value_, 0.01f);
        v.Float("step", step_, 0.005f);
        v.ObjectRef("fill", fillId_);
        v.ObjectRef("knob", knobId_);
        v.Float("inset", inset_, 0.5f);
        v.ObjectRef("valueText", valueTextId_);
        value_ = (std::clamp)(value_, 0.0f, 1.0f);
        step_ = (std::clamp)(step_, 0.001f, 1.0f);
        inset_ = (std::max)(0.0f, inset_);
    }

    float UISliderComponent::ReadTarget() const {
        Audio* audio = Audio::GetInstance();
        if (target_ == "Master") return audio->GetMasterVolume();
        if (target_ == "BGM") return audio->GetBGMVolume();
        if (target_ == "SE") return audio->GetSEVolume();
        return value_;
    }

    void UISliderComponent::Start() {
        dragging_ = false;
        lastPercent_ = -1;
        value_ = (std::clamp)(ReadTarget(), 0.0f, 1.0f);
        ApplyVisuals();
    }

    void UISliderComponent::Update(float) {
        // ほかの所(スクリプトなど)で音量が変えられても、表示を合わせる
        if (!dragging_ && target_ != "None") value_ = (std::clamp)(ReadTarget(), 0.0f, 1.0f);
        ApplyVisuals();
    }

    void UISliderComponent::SetValue(float value, bool save) {
        value = (std::clamp)(value, 0.0f, 1.0f);
        // 1% より細かい差は丸める(保存した値と見た目の % がずれないように)
        value = std::round(value * 1000.0f) / 1000.0f;
        value_ = value;
        Audio* audio = Audio::GetInstance();
        if (target_ == "Master") audio->SetMasterVolume(value_);
        else if (target_ == "BGM") audio->SetBGMVolume(value_);
        else if (target_ == "SE") audio->SetSEVolume(value_);
        if (save && target_ != "None") audio->SaveVolumeSettings();
        ApplyVisuals();
    }

    void UISliderComponent::Step(int direction) {
        if (direction == 0) return;
        // 段の区切りに揃える(0.37 から +0.05 → 0.40)
        const float steps = value_ / step_;
        const float next = direction > 0 ? std::floor(steps + 1.0f + 0.001f) : std::ceil(steps - 1.0f - 0.001f);
        const float before = value_;
        SetValue(next * step_, true);
        if (std::fabs(value_ - before) > 0.0001f) Raise("UI.Slider");
    }

    void UISliderComponent::SetFromRatio(float ratio) {
        dragging_ = true;
        SetValue(ratio, false);
    }

    void UISliderComponent::EndDrag() {
        if (!dragging_) return;
        dragging_ = false;
        if (target_ != "None") Audio::GetInstance()->SaveVolumeSettings();
        Raise("UI.Slider");     // 離したときに 1 回だけ音を鳴らせるように(ドラッグ中は出さない)
    }

    float UISliderComponent::GetInsetRatio() const {
        const UIImageComponent* track = nullptr;
        for (Component* c : siblings) if ((track = dynamic_cast<UIImageComponent*>(c))) break;
        const float width = track ? track->GetWidth() : 0.0f;
        return width > 0.0f ? (std::min)(0.45f, inset_ / width) : 0.0f;
    }

    void UISliderComponent::ApplyVisuals() {
        const UIImageComponent* track = nullptr;
        for (Component* c : siblings) if ((track = dynamic_cast<UIImageComponent*>(c))) break;
        const float width = track ? track->GetWidth() : 0.0f;
        if (width > 0.0f) {
            const float inset = (std::min)(inset_, width * 0.45f);
            const float left = -width * 0.5f + inset;
            const float usable = width - inset * 2.0f;
            const float x = left + usable * value_;     // 値の位置(バーの中心から)
            if (fillId_ != 0) {
                GameObject fill = owner.WithId(fillId_);
                if (auto* image = FindComponent<UIImageComponent>(fill)) {
                    // 左端はバーの左端に揃えたまま、値の位置まで伸ばす
                    const float fillWidth = (std::max)(0.0f, x + width * 0.5f);
                    image->SetSize(fillWidth, image->GetHeight());
                    Vector3 p = fill.GetPosition();
                    p.x = -width * 0.5f + fillWidth * 0.5f;
                    fill.SetPosition(p);
                    fill.SetActive(fillWidth > 0.5f);
                }
            }
            if (knobId_ != 0) {
                GameObject knob = owner.WithId(knobId_);
                Vector3 p = knob.GetPosition();
                p.x = x;
                knob.SetPosition(p);
            }
        }
        const int percent = static_cast<int>(std::lround(value_ * 100.0f));
        if (percent != lastPercent_) {
            lastPercent_ = percent;
            if (valueTextId_ != 0) {
                if (auto* text = FindComponent<UITextComponent>(owner.WithId(valueTextId_))) text->SetContent(std::to_string(percent) + "%");
            }
        }
    }

    const std::vector<std::string>& UIScreenComponent::OpenAnimations() {
        static const std::vector<std::string> a = { "None", "PopUp" };
        return a;
    }

    const std::vector<std::string>& UIScreenComponent::Modes() {
        static const std::vector<std::string> m = { "Pause", "Overlay" };
        return m;
    }

} // namespace EGGEngine
