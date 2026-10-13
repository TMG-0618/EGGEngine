#include "EGGEngine/Component/UIComponents.h"

namespace EGGEngine {

    void UIImageComponent::Reflect(PropertyVisitor& v) {
        v.Asset("texture", texture_, UIPlatform::kImageExtensions);
        v.Float("width", width_, 1.0f);
        v.Float("height", height_, 1.0f);
        v.Color("color", color_);
    }

    void UITextComponent::Reflect(PropertyVisitor& v) {
        v.Text("text", text_);
        v.Asset("fontFile", fontFile_, UIPlatform::kFontExtensions);
        v.String("font", font_);
        v.Float("fontSize", fontSize_, 0.5f);
        v.Bool("bold", bold_);
        v.Choice("align", align_, Alignments());
        v.Color("color", color_);
        v.Choice("appear", appear_, Appears());
        v.Float("appearInterval", appearInterval_, 0.005f);
        v.Bool("appearLoop", appearLoop_);
        v.Choice("motion", motion_, Motions());
        v.Float("motionSpeed", motionSpeed_, 0.05f);
        v.Float("motionStrength", motionStrength_, 0.1f);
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
        v.Bool("selectedOnStart", selectedOnStart_);
        v.Float("highlightScale", highlightScale_, 0.01f);
        v.Float("scaleSpeed", scaleSpeed_, 0.1f);
        v.Color("highlightColor", highlightColor_);
        v.Choice("onClick", action_, Actions());
        v.Choice("scene", sceneName_, UIPlatform::GetSceneNames());
        v.ObjectRef("target", targetObjectId_);
        v.String("clickEvent", clickEvent_);
    }

    void UIButtonComponent::Click() {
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

    const std::vector<std::string>& UIButtonComponent::Actions() {
        static const std::vector<std::string> a = { "ChangeScene", "Show", "Hide", "Toggle", "Quit" };
        return a;
    }

    void UIButtonComponent::Show(GameObject target) {
        if (!target.IsValid()) return;
        target.SetActive(true);
        if (events) events->FocusUI(target.GetId(), owner.GetId());
    }

} // namespace EGGEngine
