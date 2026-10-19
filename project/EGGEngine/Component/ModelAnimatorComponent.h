#pragma once
// ============================================================
// ModelAnimator : ボーン付きモデル (FBX) のアニメーションを再生するコンポーネント
//
//   モデル (FBX) を表示しているオブジェクトに付けるだけで動く。
//
//   ■Inspector の設定
//     clip            : 再生するアニメーション (Blender のアクション / FBX のテイク。モデルから一覧が出る)
//     playOnStart     : Play 開始時に自動で再生する
//     loop            : Loop = 繰り返す / Once = 1 回で止まる (最後のポーズのまま) / PingPong = 行ったり来たり
//     speed           : 再生速度 (1 = 等速、2 = 倍速、0.5 = スロー、マイナス = 逆再生)
//     startTime       : 再生を始める時間 (秒)
//     previewInEditor : 編集中も Scene / Game ビューで動かして見る (Inspector の Animation Preview で一時停止・コマ送りもできる)
//
//   ■コードから (C++)
//     auto* anim = FindComponent<ModelAnimatorComponent>(owner);
//     anim->Play("Run");              // 名前で切り替えて最初から再生
//     anim->Pause(); anim->Resume();  // 一時停止 / 再開
//     anim->Stop();                   // 止めて最初に戻す
//     anim->SetSpeed(2.0f);           // 速度
//     anim->SetLoopMode(AnimationLoopMode::Once);
//     anim->SetTime(1.5f);            // シーク (秒)
//     if (anim->IsFinished()) ...     // Once で最後まで行った
//
//   ■C# / KeyInput から (ActionComponent なので)
//     PlayAnimation("ModelAnimator")  : 再生 (一時停止中なら続きから、終わっていたら最初から)
//     StopAnimation("ModelAnimator")  : 一時停止
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Model/SkeletalAnimation.h"

namespace EGGEngine {

    class Model;

    struct ModelAnimatorSettings {
        std::string clip;                   // 空 = モデルの最初のアニメーション
        bool playOnStart = true;
        std::string loop = "Loop";          // Loop / Once / PingPong
        float speed = 1.0f;
        float startTime = 0.0f;
        bool previewInEditor = true;
    };

    // clipNames を渡すと clip が選択肢になる (nullptr / 空なら自由入力)
    void ReflectModelAnimatorSettings(PropertyVisitor& v, ModelAnimatorSettings& s, const std::vector<std::string>* clipNames);
    ModelAnimatorSettings ReadModelAnimatorSettings(const nlohmann::json& params);

    class ModelAnimatorComponent final : public ActionComponent {
    public:
        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;

        // value > 0 : 再生 (一時停止中なら続きから、止まっていたら最初から) / value < 0 : 一時停止
        void Execute(float value, float dt) override;

        // ---- コードから ----
        // name のアニメーションを最初から再生する (見つからなければ false)。name が空なら今のアニメーションを最初から
        bool Play(const std::string& name = "");
        // index 番目のアニメーションを最初から再生する
        bool PlayIndex(int index);
        void Pause() { player_.playing = false; }
        void Resume();
        // 止めて最初 (逆再生なら最後) に戻す
        void Stop();
        void SetSpeed(float speed) { settings_.speed = speed; player_.speed = speed; }
        float GetSpeed() const { return settings_.speed; }
        void SetLoopMode(AnimationLoopMode mode);
        AnimationLoopMode GetLoopMode() const { return player_.loop; }
        void SetTime(float seconds);
        float GetTime() const { return player_.time; }
        // 今のアニメーションの長さ (秒)
        float GetDuration() const;
        // 0〜1 (今の時間 / 長さ)
        float GetNormalizedTime() const;
        bool IsPlaying() const { return player_.playing; }
        bool IsFinished() const { return player_.finished; }
        // 今のアニメーションの番号と名前 (無ければ -1 / 空)
        int GetClipIndex() const { return player_.clip; }
        const std::string& GetClipName() const { return settings_.clip; }
        // 使えるアニメーションの名前の一覧
        std::vector<std::string> GetClipNames() const;

        const ModelAnimatorSettings& Settings() const { return settings_; }
        const AnimationPlayer& Player() const { return player_; }

    private:
        // 表示しているモデルのスキン (無ければ nullptr)。モデルの読み込みが後になっても使えるよう、毎回調べる
        const SkinnedModelData* FindSkin() const;
        // settings_.clip を番号にする (見つからなければ 0 番)
        int ResolveClip(const SkinnedModelData& skin) const;

        ModelAnimatorSettings settings_;
        AnimationPlayer player_;
        std::string resolvedClip_;          // player_.clip を決めたときの settings_.clip (Inspector で変えたら切り替える)
        bool pendingPlay_ = false;          // Start のときにモデルがまだ無かった → 見つかったら再生する
    };

} // namespace EGGEngine
