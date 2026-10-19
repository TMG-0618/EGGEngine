#include "EGGEngine/Component/ModelAnimatorComponent.h"
#include "EGGEngine/Model/Model.h"

#include <algorithm>

namespace EGGEngine {

    namespace {
        bool Contains(const std::vector<std::string>& list, const std::string& value) {
            return std::find(list.begin(), list.end(), value) != list.end();
        }
    }

    void ReflectModelAnimatorSettings(PropertyVisitor& v, ModelAnimatorSettings& s, const std::vector<std::string>* clipNames) {
        if (clipNames && !clipNames->empty()) {
            // モデルに無い名前 (未設定 / モデルを差し替えた) なら最初のアニメーションにする
            if (!Contains(*clipNames, s.clip)) s.clip = clipNames->front();
            v.Choice("clip", s.clip, *clipNames);
            if (!Contains(*clipNames, s.clip)) s.clip = clipNames->front();
        } else {
            v.String("clip", s.clip);
        }
        v.Bool("playOnStart", s.playOnStart);
        v.Choice("loop", s.loop, LoopModeNames());
        v.Float("speed", s.speed, 0.02f);
        v.Float("startTime", s.startTime, 0.02f);
        v.Bool("previewInEditor", s.previewInEditor);
        if (!Contains(LoopModeNames(), s.loop)) s.loop = "Loop";
        if (s.startTime < 0.0f) s.startTime = 0.0f;
    }

    ModelAnimatorSettings ReadModelAnimatorSettings(const nlohmann::json& params) {
        ModelAnimatorSettings s;
        JsonReadVisitor reader(params);
        ReflectModelAnimatorSettings(reader, s, nullptr);
        return s;
    }

    // ------------------------------------------------------------

    const SkinnedModelData* ModelAnimatorComponent::FindSkin() const {
        const Model* model = Model::FindBySource(owner.GetModelPath());
        return model ? model->GetSkin() : nullptr;
    }

    int ModelAnimatorComponent::ResolveClip(const SkinnedModelData& skin) const {
        if (skin.clips.empty()) return -1;
        const int index = skin.FindClip(settings_.clip);
        return index >= 0 ? index : 0;
    }

    std::vector<std::string> ModelAnimatorComponent::GetClipNames() const {
        std::vector<std::string> names;
        if (const SkinnedModelData* skin = FindSkin()) {
            for (const auto& clip : skin->clips) names.push_back(clip.name);
        }
        return names;
    }

    void ModelAnimatorComponent::Reflect(PropertyVisitor& v) {
        const std::vector<std::string> names = GetClipNames();
        ReflectModelAnimatorSettings(v, settings_, &names);
        // Play 中に Inspector で変えた速度・ループは、すぐ反映する
        player_.speed = settings_.speed;
        player_.loop = LoopModeFromName(settings_.loop);
    }

    void ModelAnimatorComponent::Start() {
        player_ = AnimationPlayer{};
        player_.speed = settings_.speed;
        player_.loop = LoopModeFromName(settings_.loop);
        pendingPlay_ = settings_.playOnStart;
        // モデルが見つかっていれば、ここでアニメーションを決める (見つからなければ Update で)
        Update(0.0f);
    }

    void ModelAnimatorComponent::Update(float dt) {
        const SkinnedModelData* skin = FindSkin();
        if (!skin || skin->clips.empty()) return;
        player_.speed = settings_.speed;
        player_.loop = LoopModeFromName(settings_.loop);

        if (player_.clip < 0 || player_.clip >= static_cast<int>(skin->clips.size())) {
            // 初めてモデルが見つかった : clip を決めて、playOnStart / Play の予約があれば再生
            const int clip = ResolveClip(*skin);
            const float duration = skin->clips[clip].duration;
            float time = (std::min)(settings_.startTime, duration);
            if (settings_.speed < 0.0f && settings_.startTime <= 0.0f) time = duration;   // 逆再生は最後から
            player_.clip = clip;
            player_.time = time;
            resolvedClip_ = settings_.clip;
            if (pendingPlay_) {
                player_.Play(clip, time);
                pendingPlay_ = false;
            }
        } else if (resolvedClip_ != settings_.clip) {
            // Inspector / コードで clip の名前が変わった : そのアニメーションに切り替える (再生中かどうかはそのまま)
            const bool wasPlaying = player_.playing;
            PlayIndex(ResolveClip(*skin));
            player_.playing = wasPlaying;
        }

        player_.Advance(dt, skin->clips[player_.clip].duration);
    }

    void ModelAnimatorComponent::Execute(float value, float /*dt*/) {
        if (value > 0.0f) {
            if (!player_.playing) Resume();     // 押しっぱなしでも最初に戻らない
        } else if (value < 0.0f) {
            Pause();
        }
    }

    bool ModelAnimatorComponent::Play(const std::string& name) {
        const SkinnedModelData* skin = FindSkin();
        if (!skin || skin->clips.empty()) {
            // モデルがまだ読まれていない : 見つかったら再生する
            if (!name.empty()) settings_.clip = name;
            player_.clip = -1;
            pendingPlay_ = true;
            return false;
        }
        int index = player_.clip;
        if (!name.empty()) index = skin->FindClip(name);
        else if (index < 0 || index >= static_cast<int>(skin->clips.size())) index = ResolveClip(*skin);
        if (index < 0) return false;
        return PlayIndex(index);
    }

    bool ModelAnimatorComponent::PlayIndex(int index) {
        const SkinnedModelData* skin = FindSkin();
        if (!skin || index < 0 || index >= static_cast<int>(skin->clips.size())) return false;
        settings_.clip = skin->clips[index].name;
        resolvedClip_ = settings_.clip;
        player_.speed = settings_.speed;
        player_.loop = LoopModeFromName(settings_.loop);
        player_.Play(index, settings_.speed < 0.0f ? skin->clips[index].duration : 0.0f);
        pendingPlay_ = false;
        return true;
    }

    void ModelAnimatorComponent::Resume() {
        if (player_.clip < 0) { pendingPlay_ = true; return; }
        if (player_.finished) { PlayIndex(player_.clip); return; }   // 終わっていたら最初から
        player_.playing = true;
    }

    void ModelAnimatorComponent::Stop() {
        pendingPlay_ = false;
        player_.playing = false;
        player_.finished = false;
        player_.direction = 1.0f;
        player_.time = settings_.speed < 0.0f ? GetDuration() : 0.0f;
    }

    void ModelAnimatorComponent::SetLoopMode(AnimationLoopMode mode) {
        const int index = static_cast<int>(mode);
        if (index >= 0 && index < static_cast<int>(LoopModeNames().size())) settings_.loop = LoopModeNames()[index];
        player_.loop = mode;
    }

    void ModelAnimatorComponent::SetTime(float seconds) {
        player_.time = (std::clamp)(seconds, 0.0f, GetDuration());
        player_.finished = false;
    }

    float ModelAnimatorComponent::GetDuration() const {
        const SkinnedModelData* skin = FindSkin();
        if (!skin || player_.clip < 0 || player_.clip >= static_cast<int>(skin->clips.size())) return 0.0f;
        return skin->clips[player_.clip].duration;
    }

    float ModelAnimatorComponent::GetNormalizedTime() const {
        const float duration = GetDuration();
        return duration > 0.0f ? player_.time / duration : 0.0f;
    }

} // namespace EGGEngine
