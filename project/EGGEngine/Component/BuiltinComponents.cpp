#include "EGGEngine/Component/BuiltinComponents.h"
#include "EGGEngine/Component/ParticleComponents.h"
#include "EGGEngine/Component/LightComponents.h"
#include "EGGEngine/Component/WeatherComponents.h"
#include "EGGEngine/Component/WaterComponents.h"
#include "EGGEngine/Component/MaterialComponent.h"
#include "EGGEngine/Component/PostEffectComponent.h"
#include "EGGEngine/Component/ModelAnimatorComponent.h"
#include "EGGEngine/Component/AnimatorComponent.h"
#include "EGGEngine/Component/CameraRigComponents.h"
#include "EGGEngine/Component/VoxelizeComponent.h"
#include "EGGEngine/Component/FractureComponent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "EGGEngine/Component/RigidbodyComponent.h"
#include "EGGEngine/Component/JointComponent.h"
#include "EGGEngine/Component/IKComponent.h"
#include "EGGEngine/Component/FightCharacterComponent.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Animation/AnimationClip.h"
#include "EGGEngine/Component/CameraComponents.h"
#include "EGGEngine/Component/AIComponents.h"
#include "EGGEngine/Component/UIComponents.h"
#include "EGGEngine/Component/AudioComponents.h"
#include "EGGEngine/Component/UINeonLineComponent.h"
#include "EGGEngine/Component/DamagePopup.h"
#include "EGGEngine/Component/HitEffect.h"
#include "EGGEngine/Component/EffectTriggers.h"

// 組み込みコンポーネントの実装。クラスはこのファイルの中だけで使う(外からは登録名で作られる)
namespace EGGEngine {

    // ============================================================
    // MoveAction : 受け取った値に応じて direction 方向へ移動する
    //   位置の変化 = direction * value * speed * dt
    //   local = true なら、direction をオブジェクトの向きに合わせて回す
    //           (例: 前進(0,0,1) が、Y回転した向きに進む)
    // ============================================================
    class MoveAction : public ActionComponent {
    public:
        void Execute(float value, float dt) override {
            Vector3 dir = direction_;
            if (local_) {
                // オブジェクトの回転 (クォータニオン) で向きを回す
                dir = Quaternion::RotateVector(direction_, owner.GetRotationQuaternion());
            }
            owner.Translate(dir * (speed_ * value * dt));
        }

        void Reflect(PropertyVisitor& v) override {
            v.Vec3("direction", direction_, 0.05f);
            v.Float("speed", speed_, 0.1f);
            v.Bool("local", local_);
        }

    private:
        Vector3 direction_{ 1.0f, 0.0f, 0.0f };
        float speed_ = 5.0f;     // ワールド単位/秒
        bool local_ = false;
    };

    // ============================================================
    // RotateAction : 受け取った値に応じて axis まわりに回転する(度)
    //   回転量 = axis * value * speed * dt     (axis は各軸の重み。Y回転なら (0,1,0))
    //   自分の軸 (ローカル) で回す。クォータニオンを掛けるので、どの向きでもジンバルロックしない
    // ============================================================
    class RotateAction : public ActionComponent {
    public:
        void Execute(float value, float dt) override {
            const float d = speed_ * value * dt;
            owner.Rotate(Quaternion::MakeFromEulerDegrees(Vector3{ axis_.x * d, axis_.y * d, axis_.z * d }));
        }

        void Reflect(PropertyVisitor& v) override {
            v.Vec3("axis", axis_, 0.05f);
            v.Float("speed", speed_, 1.0f);
        }

    private:
        Vector3 axis_{ 0.0f, 1.0f, 0.0f };
        float speed_ = 90.0f;    // 度/秒
    };

    // ============================================================
    // KeyInput : キー / スティックの入力を値(-1〜+1)にして、target の動作へ渡す
    //   target      : 同じオブジェクト上の動作コンポーネント("MoveAction", "MoveAction#2" ...)
    //   positiveKey : 押すと +1       negativeKey : 押すと -1   (None で未使用)
    //   mode        : Hold = 押している間ずっと / Pressed = 押した瞬間だけ(ジャンプ等向け)
    //   padAxis     : ゲームパッドのスティック軸も足す(Hold のみ)
    //   scale       : 最終的な値に掛ける(-1 で向きを反転)
    // ============================================================
    class KeyInput : public Component {
    public:
        void Start() override { ResolveTarget(); }

        void Update(float dt) override {
            if (!target_) return;
            Input* in = Input::GetInstance();

            const bool pressedMode = (mode_ == "Pressed");
            auto keyActive = [&](uint8_t k) {
                if (k == 0) return false;   // None
                return pressedMode ? in->IsKeyTriggered(k) : in->IsKeyDown(k);
                };

            float value = 0.0f;
            if (keyActive(positiveKey_)) value += 1.0f;
            if (keyActive(negativeKey_)) value -= 1.0f;
            if (!pressedMode) value += ReadPadAxis(in);

            value = std::clamp(value, -1.0f, 1.0f) * scale_;
            if (value != 0.0f) target_->Execute(value, dt);
        }

        void Reflect(PropertyVisitor& v) override {
            v.Choice("target", targetLabel_, owner.GetActionLabels());
            v.Key("positiveKey", positiveKey_);
            v.Key("negativeKey", negativeKey_);
            v.Choice("mode", mode_, Modes());
            v.Choice("padAxis", padAxis_, PadAxes());
            v.Float("scale", scale_, 0.1f);
        }

    private:
        static const std::vector<std::string>& Modes() {
            static const std::vector<std::string> m = { "Hold", "Pressed" };
            return m;
        }
        static const std::vector<std::string>& PadAxes() {
            static const std::vector<std::string> a = { "None", "LeftStickX", "LeftStickY", "RightStickX", "RightStickY" };
            return a;
        }

        float ReadPadAxis(Input* in) const {
            if (!in->IsGamePadConnected()) return 0.0f;
            float s = 0.0f;
            if (padAxis_ == "LeftStickX")       s = in->GetLeftStickX();
            else if (padAxis_ == "LeftStickY")  s = in->GetLeftStickY();
            else if (padAxis_ == "RightStickX") s = in->GetRightStickX();
            else if (padAxis_ == "RightStickY") s = in->GetRightStickY();
            return std::fabs(s) > kDeadZone ? s : 0.0f;   // スティックは生値なのでデッドゾーンを付ける
        }

        // "MoveAction#2" → 種類 "MoveAction" の 2 番目、を siblings から探す
        void ResolveTarget() {
            target_ = nullptr;
            if (targetLabel_.empty()) return;

            std::string type = targetLabel_;
            int index = 1;
            const size_t hash = targetLabel_.find('#');
            if (hash != std::string::npos) {
                type = targetLabel_.substr(0, hash);
                index = std::atoi(targetLabel_.c_str() + hash + 1);
            }

            int n = 0;
            for (Component* c : siblings) {
                if (c->typeName == type && ++n == index) {
                    target_ = dynamic_cast<ActionComponent*>(c);
                    break;
                }
            }
            if (!target_) {
                std::printf("[KeyInput] target not found on '%s': %s\n", owner.GetName().c_str(), targetLabel_.c_str());
            }
        }

        static constexpr float kDeadZone = 0.2f;

        std::string targetLabel_;
        ActionComponent* target_ = nullptr;     // Play 中だけ有効
        uint8_t positiveKey_ = DIK_D;
        uint8_t negativeKey_ = DIK_A;
        std::string mode_ = "Hold";
        std::string padAxis_ = "None";
        float scale_ = 1.0f;
    };

    // ============================================================
    // TransformAnimation : キーフレームで Position / Rotation / Scale(ローカル) を動かす
    //   playOnStart : Play 開始時に自動再生      delay : 再生開始までの待ち(秒)
    //   loop        : 終端まで行ったら先頭に戻る  speed : 再生速度の倍率
    //   interpolation : Linear / Smooth(ease-in-out)
    //   animatePosition/Rotation/Scale : どのチャンネルを上書きするか
    //   animateJoint : 同じオブジェクトの Joint の角度をキーで動かす (関節のアニメーション)
    //   keys        : キーフレーム列(Animation ウィンドウで編集)
    //   ActionComponent なので KeyInput の target にもできる
    //     value > 0 : 再生開始(再生中は何もしない。押しっぱなしでも連続リスタートしない)
    //     value < 0 : 停止
    // ============================================================
    class TransformAnimation : public ActionComponent {
    public:
        void Start() override {
            clip_ = AnimationClip::FromJson(keys_);
            playing_ = false;
            time_ = 0.0f;
            if (playOnStart_) Play();
        }

        void Execute(float value, float /*dt*/) override {
            if (value > 0.0f) { if (!playing_) Play(); } else if (value < 0.0f) playing_ = false;
        }

        void Update(float dt) override {
            if (!playing_ || clip_.Empty()) return;

            if (delayLeft_ > 0.0f) {
                delayLeft_ -= dt;
                if (delayLeft_ > 0.0f) return;
                dt = -delayLeft_;           // 余った分を今フレームの経過時間に回す
                delayLeft_ = 0.0f;
            }

            time_ += dt * speed_;
            const float duration = clip_.Duration();
            if (duration <= 0.0f) {         // キーが1つだけ(時刻0)
                Apply(0.0f);
                playing_ = false;
                return;
            }
            if (time_ >= duration) {
                if (loop_) time_ = std::fmod(time_, duration);
                else { time_ = duration; playing_ = false; }
            }
            Apply(time_);
        }

        void Reflect(PropertyVisitor& v) override {
            v.Bool("playOnStart", playOnStart_);
            v.Float("delay", delay_, 0.05f);
            v.Bool("loop", loop_);
            v.Float("speed", speed_, 0.05f);
            v.Choice("interpolation", interpolation_, Interpolations());
            v.Bool("animatePosition", animatePosition_);
            v.Bool("animateRotation", animateRotation_);
            v.Bool("animateScale", animateScale_);
            v.Bool("animateJoint", animateJoint_);
            v.Json("keys", keys_);
        }

    private:
        static const std::vector<std::string>& Interpolations() {
            static const std::vector<std::string> i = { "Linear", "Smooth" };
            return i;
        }

        void Play() {
            playing_ = true;
            time_ = 0.0f;
            delayLeft_ = delay_;
        }

        void Apply(float t) {
            Keyframe k;
            if (!clip_.Evaluate(t, interpolation_ == "Smooth", k)) return;
            if (animatePosition_) owner.SetPosition(k.position);
            if (animateRotation_) owner.SetRotation(k.rotation);
            if (animateScale_)    owner.SetScale(k.scale);
            if (animateJoint_ && k.hasJoint) {
                for (Component* c : siblings) {
                    if (auto* joint = dynamic_cast<JointComponent*>(c)) { joint->SetAngle(k.joint); break; }
                }
            }
        }

        bool  playOnStart_ = true;
        float delay_ = 0.0f;
        bool  loop_ = false;
        float speed_ = 1.0f;
        std::string interpolation_ = "Linear";
        bool animatePosition_ = true;
        bool animateRotation_ = true;
        bool animateScale_ = true;
        bool animateJoint_ = true;
        nlohmann::json keys_ = nlohmann::json::array();

        // 実行時の状態
        AnimationClip clip_;
        bool  playing_ = false;
        float time_ = 0.0f;
        float delayLeft_ = 0.0f;
    };

    // ============================================================
    // TriggerEvent : 自分のトリガーコライダーに他のオブジェクトが入ったら「イベント」を発行する
    //   ※同じオブジェクトに isTrigger のコライダーを付けておくこと
    //   filterTag      : このタグのオブジェクトにだけ反応(空 = 誰でも)
    //   eventName      : 発行するイベント名(空 = 発行しない)
    //                    ゲーム側コードは SceneObjectManager::SetEventHandler で受け取る
    //   deactivateSelf : 反応したら自分を無効(非表示)にする  例: 取得アイテム
    //   respawnAfter   : 無効化してから N 秒後に復活(0 = 自動では復活しない)
    //   respawnOnEvent : このイベントが発行されたら復活(空 = 無し)
    //
    //   使い方の例
    //     ゴール        : eventName = "Goal"
    //     トゲ          : eventName = "Respawn"            (プレイヤーの Respawnable が受け取る)
    //     チェックポイント: eventName = "Checkpoint"
    //     回復アイテム   : eventName = "ItemTaken", deactivateSelf = true, respawnOnEvent = "Respawn"
    // ============================================================
    class TriggerEvent : public Component {
    public:
        bool RunsWhenInactive() const override { return true; }   // 無効化中も復活の処理を続ける

        void OnTriggerEnter(GameObject other) override {
            if (!owner.IsActive()) return;
            if (!filterTag_.empty() && other.GetTag() != filterTag_) return;
            Raise(eventName_);
            if (deactivateSelf_) {
                owner.SetActive(false);
                respawnTimer_ = respawnAfter_;
            }
        }

        void Update(float dt) override {
            if (owner.IsActive() || respawnTimer_ <= 0.0f) return;
            respawnTimer_ -= dt;
            if (respawnTimer_ <= 0.0f) owner.SetActive(true);
        }

        void OnEvent(const std::string& name, GameObject /*sender*/) override {
            if (!respawnOnEvent_.empty() && name == respawnOnEvent_ && !owner.IsActive()) {
                owner.SetActive(true);
                respawnTimer_ = 0.0f;
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.String("filterTag", filterTag_);
            v.String("eventName", eventName_);
            v.Bool("deactivateSelf", deactivateSelf_);
            v.Float("respawnAfter", respawnAfter_, 0.1f);
            v.String("respawnOnEvent", respawnOnEvent_);
        }

    private:
        std::string filterTag_ = "Player";
        std::string eventName_;
        bool deactivateSelf_ = false;
        float respawnAfter_ = 0.0f;
        std::string respawnOnEvent_;

        float respawnTimer_ = 0.0f;     // 実行時の状態
    };

    // ============================================================
    // Respawnable : 指定したイベントが来たら、開始時の姿勢に戻って有効になる
    //   respawnEvent    : このイベントで復帰(空 = 無効)
    //   checkpointEvent : このイベントを送ってきたオブジェクトの位置を、以後の復帰位置にする(空 = 無効)
    //   プレイヤーに付ければ「トゲに触れる → Respawn → 最後のチェックポイントへ戻る」になる
    // ============================================================
    class Respawnable : public Component {
    public:
        bool RunsWhenInactive() const override { return true; }   // 無効(死亡中)でもイベントは受け取る

        void Start() override {
            spawnPosition_ = owner.GetPosition();
            spawnRotation_ = owner.GetRotation();
            spawnScale_ = owner.GetScale();
        }

        void OnEvent(const std::string& name, GameObject sender) override {
            if (!respawnEvent_.empty() && name == respawnEvent_) {
                owner.SetPosition(spawnPosition_);
                owner.SetRotation(spawnRotation_);
                owner.SetScale(spawnScale_);
                owner.SetActive(true);
            } else if (!checkpointEvent_.empty() && name == checkpointEvent_) {
                spawnPosition_ = sender.GetPosition();
            }
        }

        void Reflect(PropertyVisitor& v) override {
            v.String("respawnEvent", respawnEvent_);
            v.String("checkpointEvent", checkpointEvent_);
        }

    private:
        std::string respawnEvent_ = "Respawn";
        std::string checkpointEvent_ = "Checkpoint";

        Vector3 spawnPosition_{ 0.0f, 0.0f, 0.0f };   // 実行時の状態
        Vector3 spawnRotation_{ 0.0f, 0.0f, 0.0f };
        Vector3 spawnScale_{ 1.0f, 1.0f, 1.0f };
    };

    // 組み込みコンポーネントの登録(本来はエンジン初期化で1回。二重登録は無視される)
    void RegisterBuiltinComponents() {
        auto& r = ComponentRegistry::Get();
        r.Register<MoveAction>("MoveAction");
        r.Register<RotateAction>("RotateAction");
        r.Register<KeyInput>("KeyInput");
        r.Register<TransformAnimation>("TransformAnimation");
        r.Register<TriggerEvent>("TriggerEvent");
        r.Register<Respawnable>("Respawnable");
        r.Register<RigidbodyComponent>("Rigidbody");
        r.Register<JointComponent>("Joint");
        r.Register<IKComponent>("IK");
        r.Register<FightCharacterComponent>("FightCharacter");
        r.Register<CameraComponent>("CameraComponent");
        r.Register<FollowCamera>("FollowCamera");
        r.Register<SwitchCamera>("SwitchCamera");
        r.Register<CameraRig>("CameraRig");
        r.Register<CameraArea>("CameraArea");
        r.Register<Voxelize>("Voxelize");
        r.Register<FractureComponent>("Fracture");
        r.Register<BehaviorTreeAgent>("BehaviorTreeAgent");
        r.Register<DifficultySetter>("DifficultySetter");
        r.Register<ParticleEmitterComponent>("ParticleEmitter");
        r.Register<ParticleFieldComponent>("ParticleField");
        r.Register<PointLightComponent>("PointLight");
        r.Register<SpotLightComponent>("SpotLight");
        r.Register<RainComponent>("Rain");
        r.Register<PuddleComponent>("Puddle");
        r.Register<WaterVolumeComponent>("WaterVolume");
        r.Register<MaterialComponent>("Material");
        r.Register<PostEffectComponent>("PostEffect");
        r.Register<ModelAnimatorComponent>("ModelAnimator");
        r.Register<AnimatorComponent>("Animator");
        // 演出 (どのゲームでも使える物)
        r.Register<ImpactWave>("ImpactWave");
        r.Register<ParticleBurstTrigger>("ParticleBurstTrigger");
        r.Register<HitEffect>("HitEffect");
        r.Register<HitFlashPart>("HitFlashPart");
        r.Register<DamagePopup>("DamagePopup");
        RegisterUIComponents();
        RegisterAudioComponents();
        RegisterNeonLineComponents();
        // ゲーム固有の C++ コンポーネントは Assets/NativeComponents/GameComponents.cpp で登録している

        // ---- Add Component の見出し ----
        struct Entry { const char* category; std::vector<const char*> types; };
        static const Entry kCategories[] = {
            { "カメラ",         { "CameraComponent", "CameraRig", "CameraArea", "FollowCamera", "SwitchCamera" } },
            { "描画・ライト",   { "Material", "PostEffect", "Voxelize", "PointLight", "SpotLight" } },
            { "天気・水",       { "Rain", "Puddle", "WaterVolume" } },
            { "物理",           { "Rigidbody" } },
            { "アニメーション", { "Animator", "TransformAnimation", "ModelAnimator", "Joint", "IK", "FightCharacter" } },
            { "入力・動作",     { "KeyInput", "MoveAction", "RotateAction" } },
            { "イベント",       { "TriggerEvent", "Respawnable" } },
            { "AI",             { "BehaviorTreeAgent", "DifficultySetter" } },
            { "エフェクト",     { "ParticleEmitter", "ParticleField", "ParticleBurstTrigger", "ImpactWave", "HitEffect", "HitFlashPart", "DamagePopup", "Fracture" } },
            { "オーディオ",     { "PlaySound", "StopSound", "SoundVolume" } },
            { "UI",             { "UICanvas", "UIImage", "UIText", "UIButton", "UIGauge", "UISlider", "UIScreen", "UIInputPrompt", "UINeonLine" } },
        };
        for (const auto& e : kCategories) {
            for (const char* type : e.types) r.SetCategory(type, e.category);
        }
    }

    const std::vector<std::string>& ComponentCategoryOrder() {
        static const std::vector<std::string> order = {
            "カメラ", "描画・ライト", "物理", "アニメーション", "入力・動作", "イベント", "AI", "エフェクト", "オーディオ", "UI",
            kScriptCategory, kGameCategory,
        };
        return order;
    }

} // namespace EGGEngine
