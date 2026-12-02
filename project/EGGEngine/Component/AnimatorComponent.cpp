#include "AnimatorComponent.h"

#include <cmath>
#include <cstdio>

namespace EGGEngine {

    void AnimatorComponent::Reflect(PropertyVisitor& v) {
        v.Asset("controller", controllerPath_, Anim::kControllerExtension);
        v.Float("speed", speed_, 0.05f);
        v.Bool("broadcastEvents", broadcastEvents_);
        v.Label("ステートと遷移は Animation ウィンドウの「Animator」タブ、クリップは「クリップ」タブで編集します");
    }

    // ---------------- 準備 ----------------
    GameObject AnimatorComponent::Resolve(const std::string& path) {
        if (path.empty()) return owner;
        const auto it = resolved_.find(path);
        if (it != resolved_.end()) return it->second;
        GameObject cur = owner;
        size_t start = 0;
        while (cur.IsValid() && start <= path.size()) {
            const size_t slash = path.find('/', start);
            const std::string name = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            GameObject next;
            for (const GameObject& c : cur.GetChildren()) {
                if (c.GetName() == name) { next = c; break; }
            }
            cur = next;
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        if (!cur.IsValid()) std::printf("[Animator] '%s' : '%s' が見つかりません\n", owner.GetName().c_str(), path.c_str());
        resolved_[path] = cur;
        return cur;
    }

    void AnimatorComponent::Start() {
        started_ = true;
        controller_ = Anim::Controller{};
        states_.clear();
        params_.clear();
        paramTypes_.clear();
        resolved_.clear();
        channels_.clear();
        cur_ = Playing{};
        prev_ = Playing{};
        if (controllerPath_.empty()) return;
        if (!Anim::LoadController(controllerPath_, controller_)) {
            std::printf("[Animator] コントローラーを読めません : %s\n", controllerPath_.c_str());
            return;
        }
        for (const auto& p : controller_.parameters) {
            params_[p.name] = p.type == Anim::ParamType::Trigger ? 0.0f : p.defaultValue;
            paramTypes_[p.name] = p.type;
        }
        // クリップを読んで、トラックを動かすオブジェクトに結びつける (先に全部作ってから。トラックへのポインタを持つので)
        states_.resize(controller_.states.size());
        for (size_t i = 0; i < controller_.states.size(); ++i) {
            StateRuntime& s = states_[i];
            const std::string& clipPath = controller_.states[i].clip;
            if (clipPath.empty()) continue;
            if (!Anim::LoadClip(clipPath, s.clip)) {
                std::printf("[Animator] クリップを読めません : %s\n", clipPath.c_str());
                continue;
            }
            s.hasClip = true;
        }
        auto currentValue = [](const GameObject& g, Anim::Prop prop) {
            switch (prop) {
            case Anim::Prop::Position: return Anim::Value::FromVector(g.GetPosition());
            case Anim::Prop::Rotation: return Anim::Value::FromQuat(g.GetRotationQuaternion());
            case Anim::Prop::Scale:    return Anim::Value::FromVector(g.GetScale());
            default:                   return Anim::Value::FromBool(g.IsActive());
            }
        };
        for (StateRuntime& s : states_) {
            for (const Anim::Track& t : s.clip.tracks) {
                GameObject target = Resolve(t.path);
                if (!target.IsValid()) continue;
                s.bindings.push_back(Binding{ &t, target });
                bool known = false;
                for (const Channel& c : channels_) if (c.target.GetId() == target.GetId() && c.prop == t.prop) { known = true; break; }
                if (!known) channels_.push_back(Channel{ target, t.prop, currentValue(target, t.prop) });
            }
        }
        for (StateRuntime& s : states_) {
            s.channelBinding.assign(channels_.size(), -1);
            for (size_t b = 0; b < s.bindings.size(); ++b) {
                for (size_t c = 0; c < channels_.size(); ++c) {
                    if (channels_[c].target.GetId() == s.bindings[b].target.GetId() && channels_[c].prop == s.bindings[b].track->prop) {
                        s.channelBinding[c] = static_cast<int>(b);
                        break;
                    }
                }
            }
        }
        const int first = controller_.FindState(controller_.defaultState);
        StartState(first >= 0 ? first : (states_.empty() ? -1 : 0), 0.0f);
        ApplyPose();
    }

    // ---------------- パラメータ ----------------
    void AnimatorComponent::SetParam(const std::string& name, float value) {
        auto it = params_.find(name);
        if (it == params_.end()) {
            std::printf("[Animator] パラメータがありません : %s\n", name.c_str());
            return;
        }
        it->second = value;
    }
    float AnimatorComponent::GetParam(const std::string& name) const {
        const auto it = params_.find(name);
        return it != params_.end() ? it->second : 0.0f;
    }
    void AnimatorComponent::SetTrigger(const std::string& name) { SetParam(name, 1.0f); }
    void AnimatorComponent::ResetTrigger(const std::string& name) {
        auto it = params_.find(name);
        if (it != params_.end()) it->second = 0.0f;
    }

    // ---------------- ステート ----------------
    const std::string& AnimatorComponent::GetStateName() const {
        static const std::string kEmpty;
        if (cur_.state < 0 || cur_.state >= static_cast<int>(controller_.states.size())) return kEmpty;
        return controller_.states[cur_.state].name;
    }

    float AnimatorComponent::GetNormalizedTime() const {
        if (cur_.state < 0 || !states_[cur_.state].hasClip) return 0.0f;
        const float len = states_[cur_.state].clip.length;
        return len > 1.0e-5f ? cur_.time / len : 1.0f;
    }

    bool AnimatorComponent::Play(const std::string& state, float fade) {
        const int index = controller_.FindState(state);
        if (index < 0) {
            std::printf("[Animator] ステートがありません : %s\n", state.c_str());
            return false;
        }
        StartState(index, fade);
        return true;
    }

    void AnimatorComponent::StartState(int index, float fade) {
        if (fade > 0.0f && cur_.state >= 0) {
            prev_ = cur_;
            fadeTime_ = 0.0f;
            fadeDuration_ = fade;
        } else {
            prev_ = Playing{};
        }
        cur_.state = index;
        cur_.time = 0.0f;
        if (index >= 0) FireEvents(index, -1.0f, 0.0f);         // 0 秒のイベント
    }

    float AnimatorComponent::ClipTime(const Playing& p) const {
        if (p.state < 0 || !states_[p.state].hasClip) return 0.0f;
        const Anim::Clip& c = states_[p.state].clip;
        if (c.length <= 1.0e-5f) return 0.0f;
        if (c.loop) {
            float t = std::fmod(p.time, c.length);
            if (t < 0.0f) t += c.length;
            return t;
        }
        return std::clamp(p.time, 0.0f, c.length);
    }

    bool AnimatorComponent::ConditionsMet(const Anim::Transition& t) const {
        for (const auto& c : t.conditions) {
            const float v = GetParam(c.param);
            switch (c.mode) {
            case Anim::CondMode::If:       if (!(v > 0.5f)) return false; break;
            case Anim::CondMode::IfNot:    if (v > 0.5f) return false; break;
            case Anim::CondMode::Greater:  if (!(v > c.threshold)) return false; break;
            case Anim::CondMode::Less:     if (!(v < c.threshold)) return false; break;
            case Anim::CondMode::Equals:   if (std::fabs(v - c.threshold) > 1.0e-4f) return false; break;
            case Anim::CondMode::NotEqual: if (std::fabs(v - c.threshold) <= 1.0e-4f) return false; break;
            }
        }
        return true;
    }

    void AnimatorComponent::CheckTransitions() {
        if (cur_.state < 0) return;
        const std::string& curName = controller_.states[cur_.state].name;
        // Any State の遷移を先に、次に今のステートからの遷移 (Unity と同じ)
        for (int pass = 0; pass < 2; ++pass) {
            for (const auto& t : controller_.transitions) {
                const bool any = t.from.empty();
                if ((pass == 0) != any) continue;
                if (!any && t.from != curName) continue;
                if (any && t.to == curName) continue;                   // Any State から今と同じステートへは行かない
                if (!t.hasExitTime && t.conditions.empty()) continue;   // 条件の無い遷移は使わない (ずっと切り替わり続けるので)
                if (t.hasExitTime && GetNormalizedTime() < t.exitTime) continue;
                if (!ConditionsMet(t)) continue;
                const int to = controller_.FindState(t.to);
                if (to < 0) continue;
                // 使った Trigger を戻す
                for (const auto& c : t.conditions) {
                    const auto it = paramTypes_.find(c.param);
                    if (it != paramTypes_.end() && it->second == Anim::ParamType::Trigger) ResetTrigger(c.param);
                }
                StartState(to, t.duration);
                return;
            }
        }
    }

    void AnimatorComponent::FireEvents(int state, float from, float to) {
        if (state < 0 || !states_[state].hasClip) return;
        const Anim::Clip& c = states_[state].clip;
        if (c.events.empty()) return;
        auto send = [&](const std::string& name) {
            if (name.empty()) return;
            if (broadcastEvents_) { Raise(name); return; }
            for (Component* comp : siblings) if (comp && comp != this) comp->OnEvent(name, owner);
        };
        // from < t <= to (ループで 1 周を越えたら、周ごとに)
        const float len = c.length;
        if (!c.loop || len <= 1.0e-5f) {
            for (const auto& e : c.events) if (e.time > from && e.time <= to) send(e.name);
            return;
        }
        float a = from, b = to;
        int guard = 0;
        while (a < b && guard++ < 8) {
            const float loopStart = std::floor((a < 0.0f ? 0.0f : a) / len) * len;
            const float segEnd = (std::min)(b, loopStart + len);
            for (const auto& e : c.events) {
                const float et = loopStart + e.time;
                if (et > a && et <= segEnd) send(e.name);
            }
            a = segEnd;
        }
    }

    // ---------------- 毎フレーム ----------------
    void AnimatorComponent::Update(float dt) {
        if (!started_ || cur_.state < 0) return;
        const float d = dt * speed_;
        const float stateSpeed = controller_.states[cur_.state].speed;
        const float before = cur_.time;
        cur_.time += d * stateSpeed;
        // ループしないクリップは最後で止まる (イベントは最後まで)
        if (states_[cur_.state].hasClip && !states_[cur_.state].clip.loop) {
            cur_.time = (std::min)(cur_.time, states_[cur_.state].clip.length);
        }
        if (cur_.time > before) FireEvents(cur_.state, before, cur_.time);
        if (prev_.state >= 0) {
            prev_.time += d * controller_.states[prev_.state].speed;
            fadeTime_ += d;
            if (fadeTime_ >= fadeDuration_) prev_ = Playing{};
        }
        CheckTransitions();
        ApplyPose();
    }

    void AnimatorComponent::ApplyPose() {
        if (cur_.state < 0) return;
        const bool fading = prev_.state >= 0 && fadeDuration_ > 0.0f;
        const float w = fading ? std::clamp(fadeTime_ / fadeDuration_, 0.0f, 1.0f) : 1.0f;
        const float tCur = ClipTime(cur_);
        const float tPrev = ClipTime(prev_);

        // そのステートでの値 (動かさない値は最初の値)
        auto valueIn = [&](int state, float t, size_t channel) {
            const StateRuntime& s = states_[state];
            const int b = channel < s.channelBinding.size() ? s.channelBinding[channel] : -1;
            Anim::Value v = channels_[channel].defaultValue;
            if (b >= 0) s.bindings[b].track->Sample(t, v);
            return v;
        };
        for (size_t c = 0; c < channels_.size(); ++c) {
            Channel& ch = channels_[c];
            Anim::Value v = valueIn(cur_.state, tCur, c);
            if (fading && w < 1.0f) v = Anim::Blend(ch.prop, valueIn(prev_.state, tPrev, c), v, w);
            switch (ch.prop) {
            case Anim::Prop::Position: ch.target.SetPosition(v.AsVector()); break;
            case Anim::Prop::Rotation: ch.target.SetRotationQuaternion(v.AsQuat()); break;
            case Anim::Prop::Scale:    ch.target.SetScale(v.AsVector()); break;
            case Anim::Prop::Active:   ch.target.SetActive(v.AsBool()); break;
            default: break;
            }
        }
    }

} // namespace EGGEngine
