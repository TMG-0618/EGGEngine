#pragma once
// ============================================================================
//  Animator : アニメーターコントローラー (*.controller.json) で、子のオブジェクトをクリップ (*.anim.json) どおりに動かす
//             (Unity の Animator と同じ考え方。ステートと遷移、パラメータ、クロスフェード、アニメーションイベント)
//
//  ■Inspector
//    controller : 使うアニメーターコントローラー (Animation ウィンドウの「Animator」タブで作る・編集する)
//    speed      : 再生の速さ (1 = 等速。0 で止まる)
//    broadcastEvents : アニメーションイベントを、全部のコンポーネントにも送る (Raise と同じ)。
//                      オフのときは、このオブジェクトのコンポーネント (スクリプト) の OnEvent(name, sender) だけに送る
//
//  ■今のステートのクリップに無い値 (別のステートだけが動かす関節など) は、最初 (Play を始めたとき) の値に戻る (Unity の Write Defaults)
//
//  ■順番
//    Update の中でポーズを書く。スクリプトで上書きしたい関節 (プレイヤーの方を向く土台など) は、
//    スクリプトの LateUpdate で書くか、クリップでその関節を動かさない
//
//  ■スクリプト (AngelScript) から
//    Animator::SetTrigger(gameObject, "Slam");      Animator::SetBool(gameObject, "Angry", true);
//    Animator::SetFloat(gameObject, "Speed", 2.0f); Animator::SetInteger(gameObject, "Phase", 2);
//    Animator::Play(gameObject, "Idle");            Animator::CrossFade(gameObject, "Idle", 0.2f);
//    if (Animator::IsInState(gameObject, "Slam")) ...   Animator::GetNormalizedTime(gameObject)  (0〜1、ループで 1 を超える)
// ============================================================================
#include <map>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Animation/AnimClip.h"

namespace EGGEngine {

    class AnimatorComponent final : public Component {
    public:
        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        // ---- パラメータ ----
        void SetTrigger(const std::string& name);
        void ResetTrigger(const std::string& name);
        void SetBool(const std::string& name, bool value) { SetParam(name, value ? 1.0f : 0.0f); }
        void SetFloat(const std::string& name, float value) { SetParam(name, value); }
        void SetInteger(const std::string& name, int value) { SetParam(name, static_cast<float>(value)); }
        bool GetBool(const std::string& name) const { return GetParam(name) > 0.5f; }
        float GetFloat(const std::string& name) const { return GetParam(name); }
        int GetInteger(const std::string& name) const { return static_cast<int>(std::lround(GetParam(name))); }
        bool HasParameter(const std::string& name) const { return params_.count(name) != 0; }

        // ---- ステート ----
        // state へすぐ切り替える (fade 秒でクロスフェード。0 = すぐ)。無ければ false
        bool Play(const std::string& state, float fade = 0.0f);
        const std::string& GetStateName() const;
        bool IsInState(const std::string& state) const { return GetStateName() == state; }
        // 今のステートの進み具合 (クリップの長さで割った時間。ループしていると 1 を超える)
        float GetNormalizedTime() const;
        bool IsInTransition() const { return prev_.state >= 0; }

        void SetSpeed(float s) { speed_ = s; }
        float GetSpeed() const { return speed_; }

        const std::string& GetControllerPath() const { return controllerPath_; }

    private:
        struct Binding {                    // クリップのトラック → 動かすオブジェクト
            const Anim::Track* track = nullptr;
            GameObject target;
        };
        struct StateRuntime {
            Anim::Clip clip;
            bool hasClip = false;
            std::vector<Binding> bindings;
            std::vector<int> channelBinding;    // channels_ の番号 → bindings の番号 (このステートが動かさなければ -1)
        };
        // どれかのステートが動かす値 1 つ (オブジェクト + Position / Rotation …)。
        // 今のステートが動かさない値は、最初の値 (defaultValue) に戻す (Unity の Write Defaults と同じ)
        struct Channel {
            GameObject target;
            Anim::Prop prop = Anim::Prop::Rotation;
            Anim::Value defaultValue;
        };
        struct Playing {
            int state = -1;
            float time = 0.0f;              // 秒 (クリップの時間)
        };

        void SetParam(const std::string& name, float value);
        float GetParam(const std::string& name) const;
        GameObject Resolve(const std::string& path);
        void StartState(int index, float fade);
        void CheckTransitions();
        bool ConditionsMet(const Anim::Transition& t) const;
        float ClipTime(const Playing& p) const;          // ループ / 止まりを考えた、クリップの中の時間
        void FireEvents(int state, float from, float to);
        void ApplyPose();

        std::string controllerPath_;
        float speed_ = 1.0f;
        bool broadcastEvents_ = false;

        // 実行時
        Anim::Controller controller_;
        std::vector<StateRuntime> states_;
        std::map<std::string, float> params_;
        std::map<std::string, Anim::ParamType> paramTypes_;
        std::map<std::string, GameObject> resolved_;
        std::vector<Channel> channels_;
        Playing cur_;
        Playing prev_;                      // クロスフェード中の前のステート (state < 0 = していない)
        float fadeTime_ = 0.0f;
        float fadeDuration_ = 0.0f;
        bool started_ = false;
    };

} // namespace EGGEngine
