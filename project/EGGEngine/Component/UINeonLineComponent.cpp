#include "EGGEngine/Component/UINeonLineComponent.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "EGGEngine/UI/UIGauge.h"

namespace EGGEngine {

    namespace {
        // 1 拍の形 (時刻 (秒、拍の始まりから), 高さ)。P 波 → Q → R (鋭い山) → S → T 波
        struct Key { float time; float value; };
        constexpr Key kBeatShape[] = {
            { 0.00f,  0.00f },
            { 0.04f,  0.05f }, { 0.08f,  0.11f }, { 0.12f,  0.05f }, { 0.16f,  0.00f },     // P 波
            { 0.20f, -0.12f },                                                              // Q
            { 0.235f, 1.00f },                                                              // R
            { 0.27f, -0.36f },                                                              // S
            { 0.30f,  0.00f },
            { 0.36f,  0.09f }, { 0.42f,  0.18f }, { 0.48f,  0.09f }, { 0.54f,  0.00f },     // T 波
        };
        constexpr float kBeatLength = 0.54f;

        std::map<std::string, std::vector<Vector2>>& PointRegistry() {
            static std::map<std::string, std::vector<Vector2>> points;
            return points;
        }

        float Lerp(float a, float b, float t) { return a + (b - a) * t; }
    }

    void UINeonLineComponent::Reflect(PropertyVisitor& v) {
        static const std::vector<std::string> kModes = { "Heartbeat", "Points" };
        v.Choice("mode", mode_, kModes);
        v.Float("width", width_, 1.0f);
        v.Float("height", height_, 1.0f);
        v.Color("coreColor", coreColor_);
        v.Float("coreWidth", coreWidth_, 0.05f);
        v.Color("glowColor", glowColor_);
        v.Float("glowWidth", glowWidth_, 0.1f);
        v.Float("fadeLeft", fadeLeft_, 1.0f);
        v.Float("fadeRight", fadeRight_, 1.0f);
        v.Float("headRadius", headRadius_, 0.1f);
        v.Float("headBoost", headBoost_, 0.01f);
        v.Float("opacity", opacity_, 0.01f);
        v.Bool("additive", additive_);
        v.Choice("max", maxName_, UIGauge::Names(UIGauge::Kind::Max));
        v.Choice("data", dataName_, UIGauge::Names(UIGauge::Kind::Data));
        v.Float("preview", preview_, 0.01f);
        v.Float("bpm", bpm_, 0.5f);
        v.Float("weakBpm", weakBpm_, 0.5f);
        v.Float("sweepTime", sweepTime_, 0.05f);
        v.Float("amplitude", amplitude_, 0.01f);
        v.Float("minAmplitude", minAmplitude_, 0.01f);
        v.Float("smoothSpeed", smoothSpeed_, 0.05f);
        v.Bool("flatlineAtZero", flatlineAtZero_);
        v.String("pointsName", pointsName_);

        width_ = (std::max)(width_, 1.0f);
        height_ = (std::max)(height_, 1.0f);
        coreWidth_ = (std::max)(coreWidth_, 0.1f);
        glowWidth_ = (std::max)(glowWidth_, 0.1f);
        preview_ = (std::clamp)(preview_, 0.0f, 1.0f);
        bpm_ = (std::clamp)(bpm_, 10.0f, 100.0f);          // 1 拍の形 (0.54 秒) が重ならない速さまで
        weakBpm_ = (std::clamp)(weakBpm_, 10.0f, 100.0f);
        sweepTime_ = (std::max)(sweepTime_, 0.2f);
        minAmplitude_ = (std::clamp)(minAmplitude_, 0.0f, 1.0f);
        smoothSpeed_ = (std::max)(smoothSpeed_, 0.0f);
    }

    float UINeonLineComponent::GetRatio() const {
        float maxValue = 0.0f, dataValue = 0.0f;
        if (UIGauge::TryGetValue(UIGauge::Kind::Max, maxName_, maxValue) &&
            UIGauge::TryGetValue(UIGauge::Kind::Data, dataName_, dataValue)) {
            return maxValue > 0.0f ? (std::clamp)(dataValue / maxValue, 0.0f, 1.0f) : 0.0f;
        }
        return preview_;
    }

    void UINeonLineComponent::SetPoints(const std::string& name, const std::vector<Vector2>& points) {
        if (points.empty()) PointRegistry().erase(name);
        else PointRegistry()[name] = points;
    }

    void UINeonLineComponent::BuildDrawParams(HeartbeatState& state, float dt, const Vector2& center, const Vector2& scale, UINeonLine::DrawParams& out) const {
        const float width = width_ * std::fabs(scale.x);
        const float height = height_ * std::fabs(scale.y);
        out.topLeft = Vector2{ center.x - width * 0.5f, center.y - height * 0.5f };
        out.size = Vector2{ width, height };
        out.coreColor = coreColor_;
        out.glowColor = glowColor_;
        out.coreWidth = coreWidth_;
        out.glowWidth = glowWidth_;
        out.fadeLeft = fadeLeft_;
        out.fadeRight = fadeRight_;
        out.headRadius = headRadius_;
        out.headBoost = headBoost_;
        out.opacity = opacity_;
        out.additive = additive_;
        out.points.clear();

        if (mode_ == "Points") {
            auto it = PointRegistry().find(pointsName_);
            if (it == PointRegistry().end()) return;
            for (const Vector2& p : it->second) {
                if (out.points.size() >= static_cast<size_t>(UINeonLine::kMaxPoints)) break;
                out.points.push_back(Vector2{ (std::clamp)(p.x, 0.0f, 1.0f) * width, (0.5f - 0.5f * (std::clamp)(p.y, -1.0f, 1.0f)) * height });
            }
            return;
        }
        BuildHeartbeat(state, dt, width, height, out.points);
    }

    // 心電図 : 拍は時刻で覚えておき、右端 = 今、左端 = sweepTime 秒前 として流す。
    // 拍ごとに「鳴った瞬間の強さ」を覚えるので、体力が減ると、新しい拍から順に弱くなっていく
    void UINeonLineComponent::BuildHeartbeat(HeartbeatState& state, float dt, float width, float height, std::vector<Vector2>& points) const {
        const float ratio = GetRatio();
        if (!state.started) {
            state.started = true;
            state.time = 0.0f;
            state.shownRatio = ratio;
            state.beats.clear();
            // 最初から線が埋まっているように、過去の拍を入れておく
            const float period = 60.0f / Lerp(weakBpm_, bpm_, ratio);
            const bool alive = !(flatlineAtZero_ && ratio <= 0.0f);
            for (float start = -std::ceil((sweepTime_ + kBeatLength) / period) * period; start <= 0.0f; start += period) {
                if (alive) state.beats.push_back({ start, ratio });
            }
            state.nextBeat = period;
        }

        // 表示に使う割合を、今の割合へ近づける (smoothSpeed = 0 ならすぐ)
        dt = (std::clamp)(dt, 0.0f, 0.25f);
        if (smoothSpeed_ <= 0.0f) state.shownRatio = ratio;
        else if (state.shownRatio < ratio) state.shownRatio = (std::min)(ratio, state.shownRatio + smoothSpeed_ * dt);
        else state.shownRatio = (std::max)(ratio, state.shownRatio - smoothSpeed_ * dt);

        state.time += dt;
        const float shown = state.shownRatio;
        const bool dead = flatlineAtZero_ && ratio <= 0.0f;
        while (state.time >= state.nextBeat) {
            if (!dead) state.beats.push_back({ state.nextBeat, shown });
            ++state.beatCount;
            state.nextBeat += 60.0f / Lerp(weakBpm_, bpm_, shown);
        }
        const float windowStart = state.time - sweepTime_;
        while (!state.beats.empty() && state.beats.front().start + kBeatLength < windowStart) state.beats.pop_front();

        // 波形の点 (時刻, 高さ) を古い順に並べる (拍と拍の間は 0 = 平ら)
        struct Sample { float time; float value; };
        std::vector<Sample> samples;
        samples.reserve(state.beats.size() * (sizeof(kBeatShape) / sizeof(kBeatShape[0])) + 2);
        for (const Beat& beat : state.beats) {
            const float strength = beat.amplitude <= 0.0f ? 0.0f : Lerp(minAmplitude_, 1.0f, beat.amplitude) * amplitude_;
            for (const Key& key : kBeatShape) samples.push_back({ beat.start + key.time, key.value * strength });
        }
        auto valueAt = [&](float t) {
            if (samples.empty() || t <= samples.front().time || t >= samples.back().time) return 0.0f;
            const auto it = std::lower_bound(samples.begin(), samples.end(), t, [](const Sample& s, float x) { return s.time < x; });
            const Sample& b = *it;
            const Sample& a = *(it - 1);
            const float span = b.time - a.time;
            return span > 1e-6f ? Lerp(a.value, b.value, (t - a.time) / span) : b.value;
        };

        const float halfHeight = height * 0.5f;
        auto toPoint = [&](float t, float value) {
            const float x = width * (1.0f - (state.time - t) / sweepTime_);
            return Vector2{ (std::clamp)(x, 0.0f, width), halfHeight - value * halfHeight * 0.95f };
        };
        points.push_back(toPoint(windowStart, valueAt(windowStart)));
        for (const Sample& s : samples) {
            if (s.time <= windowStart || s.time >= state.time) continue;
            if (points.size() >= static_cast<size_t>(UINeonLine::kMaxPoints) - 1) break;
            points.push_back(toPoint(s.time, s.value));
        }
        points.push_back(toPoint(state.time, valueAt(state.time)));
    }

    void RegisterNeonLineComponents() {
        ComponentRegistry::Get().Register<UINeonLineComponent>("UINeonLine");
    }

} // namespace EGGEngine
