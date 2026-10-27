#pragma once
// ============================================================
// 演出のコンポーネント (イベントで動かすエフェクト)
//
//   ImpactWave : 叩きつけ・着地の衝撃波。モデル (primitive:Tube などの筒) を、イベントが届いたら
//                anchor の足もとに出して、広げながら低くつぶし、薄くして消す。
//                ・event      : 動かすイベント ("Monkey.SlamHit" など。"," で複数、"名前:値" でも動く)
//                ・anchor     : 出す場所のオブジェクト (空 = イベントを出したオブジェクト)。offset を足す
//                ・snapToGround : 下へレイを飛ばして、当たった地面の高さに置く (groundSearch m まで)
//                ・duration   : 出てから消えるまでの秒数
//                ・radiusFrom / radiusTo : 横の大きさ (拡大率。出た瞬間 → 消えるとき)。出だしで一気に広がる
//                ・heightFrom / heightTo : 縦の大きさ (拡大率)。1 → 0.3 くらいで、広がりながら低くつぶれる
//                ・spin       : 回る速さ (度 / 秒)
//                ・randomTurn : 毎回 Y の向きを変えて出す (同じ模様の並びに見えないように。衝撃波向け)
//                ・faceAway   : anchor がイベントを出したオブジェクトより左にあれば、Y を 180 度回す (ボスの向きに合わせて左右反転)
//                ・alternateFlip : 出すたびに上下を反転する (右手・左手のひっかきを交互に)
//                ・fitToAnchor : anchor の当たり判定 (1 つ目のコライダー) の箱に合わせる。箱の中心に出し、
//                               箱の大きさ ÷ fitSize の倍率を X / Y に掛ける (fitSize = 拡大率 1 のときのエフェクトの幅・高さ)
//                ・colorObject : 色を変えるモデルのオブジェクト (空 = 自分)。子にモデルを並べたときは、その 1 つを指定
//                               (同じ modelPath の子は同じモデルなので、全部同じ色になる)
//                ・color      : 色 (カラーエディタで変えられる。a = 一番濃いときの濃さ)。モデルの色をこれにする
//                ・fadeStart  : 寿命のこの割合から薄くなり始める (0 〜 1)
//                ※色はモデルごとに 1 つ (同じ modelPath のオブジェクトは同じ色になる)。衝撃波ごとに modelPath を変えておく
//                ※待っている間は自分を非表示にする (Active をオンのまま置いておけばよい)
//
//   ParticleBurstTrigger : 同じオブジェクトの ParticleEmitter を、イベントで出し始める / 止める (突進の土煙など)
//                ・playEvent  : 出し始めるイベント。burstOnPlay 個を一度に出してから、rate で出し続ける
//                ・stopEvent  : 止めるイベント (空 = playFor 秒で止める)。stopDelay 秒たってから止める
//                ・playFor    : stopEvent が来なくても、出し始めてからこの秒数で止める (0 = 止めない)
//                ※ParticleEmitter の playOnStart はオフにしておく。色は ParticleEmitter の colorStart / colorEnd
// ============================================================
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/ParticleComponents.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    namespace EffectEvents {
        // "a, b" のどれかと同じ名前か ("名前:値" の形でもよい)
        inline bool Matches(const std::string& list, const std::string& name) {
            size_t start = 0;
            while (start <= list.size()) {
                size_t end = list.find(',', start);
                if (end == std::string::npos) end = list.size();
                std::string wanted = list.substr(start, end - start);
                const size_t first = wanted.find_first_not_of(" \t");
                const size_t last = wanted.find_last_not_of(" \t");
                start = end + 1;
                if (first == std::string::npos) continue;
                wanted = wanted.substr(first, last - first + 1);
                if (name == wanted) return true;
                if (name.size() > wanted.size() && name.compare(0, wanted.size(), wanted) == 0 && name[wanted.size()] == ':') return true;
            }
            return false;
        }
    }

    // ============================================================
    // ImpactWave
    // ============================================================
    class ImpactWave final : public Component {
    public:
        bool RunsWhenInactive() const override { return true; }    // 非表示で待っている間もイベントを受け取る

        void Start() override {
            playing_ = false;
            time_ = 0.0f;
            baseRotation_ = owner.GetRotation();
            owner.SetActive(false);
        }

        void OnEvent(const std::string& name, GameObject sender) override {
            if (event_.empty() || !EffectEvents::Matches(event_, name)) return;
            GameObject anchor = anchorId_ != 0 ? owner.WithId(anchorId_) : sender;
            Vector3 position = (anchor.IsValid() ? anchor.GetWorldPosition() : owner.GetWorldPosition()) + offset_;
            fitScale_ = Vector3{ 1.0f, 1.0f, 1.0f };
            if (fitToAnchor_ && anchor.IsValid() && !anchor.GetColliders().empty()) {
                // 当たり判定の箱の中心に出して、箱の大きさに合わせる
                const ColliderData& box = anchor.GetColliders().front();
                position = Matrix4x4::Transform(box.center, anchor.GetWorldMatrix()) + offset_;
                const Vector3 s = anchor.GetScale();
                fitScale_.x = fitSize_.x > 0.0f ? std::fabs(box.size.x * s.x) / fitSize_.x : 1.0f;
                fitScale_.y = fitSize_.y > 0.0f ? std::fabs(box.size.y * s.y) / fitSize_.y : 1.0f;
            }
            if (snapToGround_ && events) {
                Vector3 hit{}, normal{};
                const Vector3 from = position + Vector3{ 0.0f, 0.5f, 0.0f };
                if (events->Raycast(from, Vector3{ 0.0f, -1.0f, 0.0f }, groundSearch_ + 0.5f, owner.GetId(), hit, normal)) position.y = hit.y;
            }
            owner.SetWorldPosition(position + Vector3{ 0.0f, lift_, 0.0f });
            // 毎回向きを変える (同じ模様の並びに見えないように)
            turn_ = randomTurn_ ? std::fmod(turn_ + 137.5f, 360.0f) : 0.0f;
            // ボスの向き : anchor が送り主より左なら左向き
            mirror_ = faceAway_ && anchor.IsValid() && sender.IsValid() && anchor.GetWorldPosition().x < sender.GetWorldPosition().x - 1.0e-3f;
            if (alternateFlip_) flipped_ = !flipped_;
            time_ = 0.0f;
            playing_ = true;
            owner.SetActive(true);
            Apply();
        }

        void Update(float dt) override {
            if (!playing_) return;
            time_ += dt;
            if (time_ >= duration_) {
                playing_ = false;
                owner.SetActive(false);
                return;
            }
            Apply();
        }

        void Reflect(PropertyVisitor& v) override {
            v.String("event", event_);
            v.ObjectRef("anchor", anchorId_);
            v.Vec3("offset", offset_, 0.02f);
            v.Bool("snapToGround", snapToGround_);
            v.Float("groundSearch", groundSearch_, 0.05f);
            v.Float("lift", lift_, 0.005f);
            v.Float("duration", duration_, 0.01f);
            v.Float("radiusFrom", radiusFrom_, 0.01f);
            v.Float("radiusTo", radiusTo_, 0.01f);
            v.Float("heightFrom", heightFrom_, 0.01f);
            v.Float("heightTo", heightTo_, 0.01f);
            v.Float("spin", spin_, 1.0f);
            v.Bool("randomTurn", randomTurn_);
            v.Bool("faceAway", faceAway_);
            v.Bool("alternateFlip", alternateFlip_);
            v.Bool("fitToAnchor", fitToAnchor_);
            v.Vec3("fitSize", fitSize_, 0.01f);
            v.ObjectRef("colorObject", colorObjectId_);
            v.Color("color", color_);
            v.Float("fadeStart", fadeStart_, 0.01f);
            duration_ = (std::max)(0.05f, duration_);
            fadeStart_ = (std::clamp)(fadeStart_, 0.0f, 0.99f);
            groundSearch_ = (std::max)(0.0f, groundSearch_);
        }

    private:
        void Apply() {
            const float u = (std::clamp)(time_ / duration_, 0.0f, 1.0f);
            const float out = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);          // 出だしで一気に広がって、だんだんゆっくり
            const float radius = radiusFrom_ + (radiusTo_ - radiusFrom_) * out;
            const float height = heightFrom_ + (heightTo_ - heightFrom_) * out;
            owner.SetScale(Vector3{ radius * fitScale_.x, height * fitScale_.y, radius * fitScale_.z });
            owner.SetRotation(Vector3{ baseRotation_.x + (flipped_ ? 180.0f : 0.0f),
                baseRotation_.y + (mirror_ ? 180.0f : 0.0f) + turn_ + spin_ * time_, baseRotation_.z });
            // 出た瞬間はさっと濃くなり (0.04 秒)、fadeStart から消える
            const float in = (std::min)(1.0f, time_ / 0.04f);
            const float fade = u <= fadeStart_ ? 1.0f : 1.0f - (u - fadeStart_) / (1.0f - fadeStart_);
            const float alpha = color_.w * in * (std::clamp)(fade, 0.0f, 1.0f) * (std::clamp)(fade, 0.0f, 1.0f);
            if (events) events->SetModelColor(colorObjectId_ != 0 ? colorObjectId_ : owner.GetId(), Vector4{ color_.x, color_.y, color_.z, alpha });
        }

        std::string event_;
        uint32_t anchorId_ = 0;
        Vector3 offset_{ 0.0f, 0.0f, 0.0f };
        bool snapToGround_ = true;
        float groundSearch_ = 3.0f;
        float lift_ = 0.02f;                // 地面と重なってちらつかないよう、少しだけ浮かせる
        float duration_ = 0.5f;
        float radiusFrom_ = 0.4f, radiusTo_ = 2.2f;
        float heightFrom_ = 1.0f, heightTo_ = 0.3f;
        float spin_ = 60.0f;
        bool randomTurn_ = true;
        bool faceAway_ = false;
        bool alternateFlip_ = false;
        uint32_t colorObjectId_ = 0;
        bool fitToAnchor_ = false;
        Vector3 fitSize_{ 1.0f, 1.0f, 1.0f };
        Vector4 color_{ 1.0f, 0.9f, 0.7f, 1.0f };
        float fadeStart_ = 0.35f;

        // 実行時の状態
        bool playing_ = false;
        float time_ = 0.0f;
        float turn_ = 0.0f;
        bool mirror_ = false;
        Vector3 fitScale_{ 1.0f, 1.0f, 1.0f };
        bool flipped_ = true;           // alternateFlip : 最初の 1 回目は反転しない (出すときに切り替えるので true から)
        Vector3 baseRotation_{ 0.0f, 0.0f, 0.0f };
    };

    // ============================================================
    // ParticleBurstTrigger
    // ============================================================
    class ParticleBurstTrigger final : public Component {
    public:
        bool RunsWhenInactive() const override { return false; }

        void Start() override {
            stopTimer_ = -1.0f;
            playTimer_ = -1.0f;
        }

        void OnEvent(const std::string& name, GameObject /*sender*/) override {
            ParticleEmitterComponent* emitter = Emitter();
            if (!emitter) return;
            if (!playEvent_.empty() && EffectEvents::Matches(playEvent_, name)) {
                emitter->Play();
                if (burstOnPlay_ > 0) emitter->Burst(burstOnPlay_);
                playTimer_ = playFor_ > 0.0f ? playFor_ : -1.0f;
                stopTimer_ = -1.0f;
            } else if (!stopEvent_.empty() && EffectEvents::Matches(stopEvent_, name)) {
                if (burstOnStop_ > 0) emitter->Burst(burstOnStop_);
                stopTimer_ = stopDelay_;
                if (stopTimer_ <= 0.0f) { emitter->Stop(); stopTimer_ = -1.0f; }
            }
        }

        void Update(float dt) override {
            ParticleEmitterComponent* emitter = Emitter();
            if (!emitter) return;
            if (stopTimer_ >= 0.0f) {
                stopTimer_ -= dt;
                if (stopTimer_ < 0.0f) { emitter->Stop(); playTimer_ = -1.0f; }
            }
            if (playTimer_ >= 0.0f) {
                playTimer_ -= dt;
                if (playTimer_ < 0.0f) emitter->Stop();
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.String("playEvent", playEvent_);
            v.Int("burstOnPlay", burstOnPlay_);
            v.String("stopEvent", stopEvent_);
            v.Int("burstOnStop", burstOnStop_);
            v.Float("stopDelay", stopDelay_, 0.01f);
            v.Float("playFor", playFor_, 0.05f);
            burstOnPlay_ = (std::max)(0, burstOnPlay_);
            burstOnStop_ = (std::max)(0, burstOnStop_);
        }

    private:
        ParticleEmitterComponent* Emitter() const {
            for (Component* c : siblings) if (auto* e = dynamic_cast<ParticleEmitterComponent*>(c)) return e;
            return nullptr;
        }

        std::string playEvent_;
        int burstOnPlay_ = 0;
        std::string stopEvent_;
        int burstOnStop_ = 0;
        float stopDelay_ = 0.0f;
        float playFor_ = 0.0f;

        // 実行時の状態
        float stopTimer_ = -1.0f;
        float playTimer_ = -1.0f;
    };

} // namespace EGGEngine
