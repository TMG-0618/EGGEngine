#pragma once
// ============================================================
// サウンドのコンポーネント (Audio のタグ付きの再生を使う)
//
//   PlaySound   : 音を鳴らす。tag を付けておくと、StopSound / SoundVolume / スクリプトから、まとめて止めたり音量を変えたりできる
//   StopSound   : tag の音を止める (fadeOut 秒かけて小さくしてから止められる)
//   SoundVolume : tag の音量を変える (fadeTime 秒かけて変えられる。あとから鳴らした同じ tag の音にも効く)
//
//   ■いつ動くか (when)
//     Start          : Play を始めたとき (オブジェクトが作られたとき)
//     TriggerEnter   : トリガー (isTrigger のコライダー) に何かが入ったとき
//     TriggerExit    : トリガーから出たとき
//     CollisionEnter : 普通のコライダーがぶつかったとき
//     CollisionExit  : 離れたとき
//     Event          : event に書いたイベントが届いたとき (RaiseEvent / C++ の Raise)
//                        "Monkey.Slam"          : その名前のイベント。"Monkey.Slam:3" のように : の後に値が付いていても動く
//                        "Monkey.Slam, Monkey.Dash" : , で区切ると、どれかが届いたとき
//                      eventFrom : Any = 誰が出したイベントでも / Self = このオブジェクトか、その親 (先祖) が出したイベントだけ
//                        (猿の子に音のオブジェクトを置いて Self にすると、その猿の行動だけに反応する)
//     Manual         : 自分では動かない。スクリプトの ExecuteAction("PlaySound") / KeyInput / C++ の Trigger() から動かす
//   otherTag : Trigger / Collision のとき、相手のタグがこれのときだけ動く (空 = 何でも)
//   delay    : 動くまで待つ秒数
//
//   ※どの when でも、ExecuteAction("PlaySound", 1) などで動かせる (同じ型が 2 つ以上あるときは "PlaySound#2")
//   ※Play を止める・シーンを切り替えると、keepOnSceneChange でない音は止まる
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    // いつ動くかの共通部分
    class SoundTriggerComponent : public ActionComponent {
    public:
        void Start() override;
        void Update(float dt) override;
        void OnTriggerEnter(GameObject other) override { Contact("TriggerEnter", other); }
        void OnTriggerExit(GameObject other) override { Contact("TriggerExit", other); }
        void OnCollisionEnter(GameObject other) override { Contact("CollisionEnter", other); }
        void OnCollisionExit(GameObject other) override { Contact("CollisionExit", other); }
        void OnEvent(const std::string& name, GameObject sender) override;
        // ExecuteAction / KeyInput から : 押した瞬間 (0 → 0 以外) に 1 回動く
        void Execute(float value, float dt) override;

        // C++ のコードから動かす (delay は効く)
        void Trigger();

    protected:
        static const std::vector<std::string>& Timings();
        void ReflectTiming(PropertyVisitor& v);
        virtual void Fire() = 0;            // 実際にすること
        virtual void OnStart() {}

    private:
        void Contact(const char* timing, GameObject other);
        bool EventMatches(const std::string& name) const;
        bool IsSelfOrAncestor(GameObject sender) const;

        std::string when_ = "Start";
        std::string event_;
        std::string eventFrom_ = "Any";
        std::string otherTag_;
        float delay_ = 0.0f;

        // 実行時の状態
        std::vector<float> waiting_;        // delay 待ちの残り秒数
        int frame_ = 0;
        int lastExecuteFrame_ = -10;
        bool executeHeld_ = false;
    };

    // ============================================================
    // PlaySound
    //   clip        : 鳴らすファイル (resources の .wav / .mp3 / .m4a など)
    //   tag         : 名前 (StopSound / SoundVolume / スクリプトの Audio.Stop("tag") で使う。空でもよい)
    //   loop        : くり返す (BGM・環境音)
    //   volume      : 音量 (0 〜。1 = そのまま)
    //   pitch       : 速さ・高さ (1 = そのまま。0.25 〜 4)
    //   randomPitch : pitch を毎回これだけばらつかせる (0.1 なら ±0.1。同じ効果音の連打が単調にならないように)
    //   fadeIn      : 秒。だんだん大きくして始める
    //   ifPlaying   : 同じ tag の音がもう鳴っているとき
    //                   Overlap = 重ねて鳴らす / Restart = 前の音を止めて鳴らし直す / Skip = 鳴らさない
    //   keepOnSceneChange : シーンを切り替えても鳴らし続ける (BGM を次のシーンでも続けたいとき。次のシーンの PlaySound は ifPlaying = Skip に)
    //   ignorePause : ゲームのポーズ中も鳴らす (ポーズメニューの音など)
    //   stopOnDestroy : このオブジェクトが消えたら止める (ループの音向け)
    //   preview / stopPreview : エディタで試しに鳴らす / 止める (チェックを入れると 1 回動いて外れる)
    // ============================================================
    class PlaySoundComponent final : public SoundTriggerComponent {
    public:
        ~PlaySoundComponent() override;
        void Reflect(PropertyVisitor& v) override;

        // スクリプト・C++ から : 今すぐ鳴らす (delay は効かない)。戻り値 = Audio のハンドル (0 = 失敗)
        uint32_t PlayNow();
        void StopNow(float fadeOut = 0.0f);
        uint32_t GetLastHandle() const { return lastHandle_; }

        void SetClip(const std::string& clip) { clip_ = clip; }
        void SetTag(const std::string& tag) { tag_ = tag; }
        void SetVolume(float volume) { volume_ = volume; }

    protected:
        void Fire() override { PlayNow(); }
        void OnStart() override;

    private:
        static const std::vector<std::string>& IfPlayingModes();

        std::string clip_;
        std::string tag_;
        bool loop_ = false;
        float volume_ = 1.0f;
        float pitch_ = 1.0f;
        float randomPitch_ = 0.0f;
        float fadeIn_ = 0.0f;
        std::string ifPlaying_ = "Overlap";
        bool keepOnSceneChange_ = false;
        bool ignorePause_ = false;
        bool stopOnDestroy_ = true;
        bool preview_ = false;
        bool stopPreview_ = false;

        std::vector<uint32_t> handles_;     // このコンポーネントが鳴らした音 (stopOnDestroy 用)
        uint32_t lastHandle_ = 0;
    };

    // ============================================================
    // StopSound
    //   tag     : 止める音の tag (空 = タグ付きの再生で鳴っている音を全部)
    //   fadeOut : 秒。だんだん小さくしてから止める
    // ============================================================
    class StopSoundComponent final : public SoundTriggerComponent {
    public:
        void Reflect(PropertyVisitor& v) override;

    protected:
        void Fire() override;

    private:
        std::string tag_;
        float fadeOut_ = 0.0f;
    };

    // ============================================================
    // SoundVolume
    //   tag      : 音量を変える音の tag (空 = 全部)
    //   volume   : 0 〜 (1 = そのまま)。PlaySound の volume に掛かる
    //   fadeTime : 秒。この時間をかけて変える
    //   ※タグの音量は覚えておかれるので、あとから鳴らした同じ tag の音にも効く (戻すときは volume 1 の SoundVolume を動かす)
    // ============================================================
    class SoundVolumeComponent final : public SoundTriggerComponent {
    public:
        void Reflect(PropertyVisitor& v) override;

    protected:
        void Fire() override;

    private:
        std::string tag_;
        float volume_ = 1.0f;
        float fadeTime_ = 0.0f;
    };

    // BuiltinComponents から呼ぶ
    void RegisterAudioComponents();

} // namespace EGGEngine
