#include "EGGEngine/Component/AudioComponents.h"

#include <algorithm>
#include <random>

#include "EGGEngine/Audio/Audio.h"

namespace EGGEngine {

    namespace {
        constexpr const char* kAudioExtensions = ".wav;.mp3;.m4a;.aac;.wma;.flac";

        // "a, b ,c" → { "a", "b", "c" }
        std::vector<std::string> SplitNames(const std::string& text) {
            std::vector<std::string> names;
            size_t start = 0;
            while (start <= text.size()) {
                size_t end = text.find(',', start);
                if (end == std::string::npos) end = text.size();
                std::string name = text.substr(start, end - start);
                const size_t first = name.find_first_not_of(" \t");
                const size_t last = name.find_last_not_of(" \t");
                if (first != std::string::npos) names.push_back(name.substr(first, last - first + 1));
                start = end + 1;
            }
            return names;
        }

        float RandomRange(float range) {
            if (range <= 0.0f) return 0.0f;
            static std::mt19937 engine{ std::random_device{}() };
            std::uniform_real_distribution<float> distribution(-range, range);
            return distribution(engine);
        }
    }

    // ============================================================
    // いつ動くか
    // ============================================================
    const std::vector<std::string>& SoundTriggerComponent::Timings() {
        static const std::vector<std::string> list = {
            "Start", "TriggerEnter", "TriggerExit", "CollisionEnter", "CollisionExit", "Event", "Manual" };
        return list;
    }

    void SoundTriggerComponent::ReflectTiming(PropertyVisitor& v) {
        v.Choice("when", when_, Timings());
        v.String("event", event_);
        static const std::vector<std::string> kFrom = { "Any", "Self" };
        v.Choice("eventFrom", eventFrom_, kFrom);
        v.String("otherTag", otherTag_);
        v.Float("delay", delay_, 0.01f);
        delay_ = (std::max)(0.0f, delay_);
    }

    void SoundTriggerComponent::Start() {
        waiting_.clear();
        frame_ = 0;
        lastExecuteFrame_ = -10;
        executeHeld_ = false;
        OnStart();
        if (when_ == "Start") Trigger();
    }

    void SoundTriggerComponent::Update(float dt) {
        ++frame_;
        // ExecuteAction / KeyInput が前のフレームで呼ばれていなければ、離したことにする
        if (lastExecuteFrame_ < frame_ - 1) executeHeld_ = false;
        if (waiting_.empty()) return;
        // 待ち時間が来たものを動かす (Fire の中で Trigger されても大丈夫なように、先に取り出す)
        std::vector<float> still;
        int ready = 0;
        for (float& t : waiting_) {
            t -= dt;
            if (t <= 0.0f) ++ready; else still.push_back(t);
        }
        waiting_ = std::move(still);
        for (int i = 0; i < ready; ++i) Fire();
    }

    void SoundTriggerComponent::Trigger() {
        if (delay_ <= 0.0f) Fire();
        else waiting_.push_back(delay_);
    }

    void SoundTriggerComponent::Execute(float value, float /*dt*/) {
        const bool held = value != 0.0f;
        if (held && !executeHeld_) Trigger();
        executeHeld_ = held;
        lastExecuteFrame_ = frame_;
    }

    void SoundTriggerComponent::Contact(const char* timing, GameObject other) {
        if (when_ != timing) return;
        if (!otherTag_.empty() && other.GetTag() != otherTag_) return;
        Trigger();
    }

    bool SoundTriggerComponent::EventMatches(const std::string& name) const {
        for (const std::string& wanted : SplitNames(event_)) {
            if (name == wanted) return true;
            if (name.size() > wanted.size() && name.compare(0, wanted.size(), wanted) == 0 && name[wanted.size()] == ':') return true;
        }
        return false;
    }

    bool SoundTriggerComponent::IsSelfOrAncestor(GameObject sender) const {
        for (GameObject o = owner; o.IsValid(); o = o.GetParent()) {
            if (o.GetId() == sender.GetId()) return true;
        }
        return false;
    }

    void SoundTriggerComponent::OnEvent(const std::string& name, GameObject sender) {
        if (when_ != "Event" || event_.empty()) return;
        if (!EventMatches(name)) return;
        if (eventFrom_ == "Self" && !IsSelfOrAncestor(sender)) return;
        Trigger();
    }

    // ============================================================
    // PlaySound
    // ============================================================
    const std::vector<std::string>& PlaySoundComponent::IfPlayingModes() {
        static const std::vector<std::string> list = { "Overlap", "Restart", "Skip" };
        return list;
    }

    PlaySoundComponent::~PlaySoundComponent() {
        if (!stopOnDestroy_ || keepOnSceneChange_) return;
        for (uint32_t handle : handles_) Audio::GetInstance()->Stop(handle, 0.0f);
    }

    void PlaySoundComponent::Reflect(PropertyVisitor& v) {
        v.Asset("clip", clip_, kAudioExtensions);
        v.String("tag", tag_);
        v.Bool("loop", loop_);
        v.Float("volume", volume_, 0.01f);
        v.Float("pitch", pitch_, 0.01f);
        v.Float("randomPitch", randomPitch_, 0.005f);
        v.Float("fadeIn", fadeIn_, 0.01f);
        v.Choice("ifPlaying", ifPlaying_, IfPlayingModes());
        v.Bool("keepOnSceneChange", keepOnSceneChange_);
        v.Bool("ignorePause", ignorePause_);
        v.Bool("stopOnDestroy", stopOnDestroy_);
        ReflectTiming(v);
        volume_ = (std::max)(0.0f, volume_);
        pitch_ = (std::clamp)(pitch_, 0.25f, 4.0f);
        randomPitch_ = (std::clamp)(randomPitch_, 0.0f, 1.0f);
        fadeIn_ = (std::max)(0.0f, fadeIn_);

        // エディタで試しに鳴らす (チェックを入れた瞬間に 1 回鳴らして、チェックを外す。保存されるのはいつも false)
        v.Bool("preview", preview_);
        v.Bool("stopPreview", stopPreview_);
        if (preview_) {
            preview_ = false;
            Audio::PlayOptions options;
            options.tag = "__preview";
            options.loop = loop_;
            options.volume = volume_;
            options.pitch = pitch_;
            options.fadeIn = fadeIn_;
            options.ignorePause = true;
            Audio::GetInstance()->StopTag("__preview");
            Audio::GetInstance()->Play(clip_, options);
        }
        if (stopPreview_) {
            stopPreview_ = false;
            Audio::GetInstance()->StopTag("__preview");
        }
    }

    void PlaySoundComponent::OnStart() {
        handles_.clear();
        lastHandle_ = 0;
        Audio::GetInstance()->Preload(clip_);   // 初めて鳴らすときに引っかからないように
    }

    uint32_t PlaySoundComponent::PlayNow() {
        Audio* audio = Audio::GetInstance();
        if (!tag_.empty() && audio->IsTagPlaying(tag_)) {
            if (ifPlaying_ == "Skip") return 0;
            if (ifPlaying_ == "Restart") audio->StopTag(tag_);
        }
        Audio::PlayOptions options;
        options.tag = tag_;
        options.loop = loop_;
        options.volume = volume_;
        options.pitch = (std::clamp)(pitch_ + RandomRange(randomPitch_), 0.25f, 4.0f);
        options.fadeIn = fadeIn_;
        options.keepOnSceneChange = keepOnSceneChange_;
        options.ignorePause = ignorePause_;
        lastHandle_ = audio->Play(clip_, options);
        if (lastHandle_ != 0) {
            // 鳴り終わった音の番号は捨てる (増え続けないように)
            handles_.erase(std::remove_if(handles_.begin(), handles_.end(),
                [audio](uint32_t h) { return !audio->IsPlaying(h); }), handles_.end());
            handles_.push_back(lastHandle_);
        }
        return lastHandle_;
    }

    void PlaySoundComponent::StopNow(float fadeOut) {
        for (uint32_t handle : handles_) Audio::GetInstance()->Stop(handle, fadeOut);
        handles_.clear();
    }

    // ============================================================
    // StopSound / SoundVolume
    // ============================================================
    void StopSoundComponent::Reflect(PropertyVisitor& v) {
        v.String("tag", tag_);
        v.Float("fadeOut", fadeOut_, 0.01f);
        fadeOut_ = (std::max)(0.0f, fadeOut_);
        ReflectTiming(v);
    }

    void StopSoundComponent::Fire() {
        Audio::GetInstance()->StopTag(tag_, fadeOut_);
    }

    void SoundVolumeComponent::Reflect(PropertyVisitor& v) {
        v.String("tag", tag_);
        v.Float("volume", volume_, 0.01f);
        v.Float("fadeTime", fadeTime_, 0.01f);
        volume_ = (std::max)(0.0f, volume_);
        fadeTime_ = (std::max)(0.0f, fadeTime_);
        ReflectTiming(v);
    }

    void SoundVolumeComponent::Fire() {
        Audio::GetInstance()->SetTagVolume(tag_, volume_, fadeTime_);
    }

    void RegisterAudioComponents() {
        auto& r = ComponentRegistry::Get();
        r.Register<PlaySoundComponent>("PlaySound");
        r.Register<StopSoundComponent>("StopSound");
        r.Register<SoundVolumeComponent>("SoundVolume");
    }

} // namespace EGGEngine
