#pragma once
// ============================================================
// SceneTransition : シーン遷移(画面を隠す → シーンを切り替える → 画面を見せる)
//
//   ■遷移を作る(コード不要)
//     エディタの Windows → Scene Transition で作る・調整する。その場でゲーム画面にプレビューできる。
//     保存先: resources/transitions/<名前>.transition.json
//
//   ■使う
//     UI のボタン      : UIButton の onClick = ChangeScene / Restart の transition 欄で選ぶ
//     コード(名前)     : SceneManager::GetInstance()->RequestChangeByName("Game", "FadeBlack");
//     コード(SceneID)  : SceneManager::GetInstance()->RequestChangeWithTransition(SceneID::Game, "Iris");
//     遷移だけ流す     : SceneTransition::Get()->Play("FadeBlack", [] { 隠れた瞬間にやること });
//
//   ■流れ
//     Out(画面を隠す。outTime 秒) → 隠れた瞬間にシーンを切り替える → Hold(holdTime 秒そのまま)
//     → In(画面を見せる。inTime 秒)
//     時間は実際の経過時間で進む(ポーズ中・ヒットストップ中でも止まらない)
// ============================================================
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    class Sprite;

    // 遷移 1 つ分の設定(*.transition.json の中身)
    struct TransitionData {
        std::string name;                       // ファイル名から決まる(保存はしない)

        // 形
        //   Fade     : 全体がだんだん色になる
        //   Wipe     : 端から幕が横切る                 (direction)
        //   Doors    : 両側から扉が閉まる               (direction = Left/Right で左右から、Up/Down で上下から)
        //   Blinds   : 細い幕が順番に閉じる(ブラインド)(direction, count, stagger)
        //   Diamonds : ひし形が順番に大きくなって埋める (direction, count, stagger)
        //   Iris     : 円が閉じていく                   (centerX / centerY)
        std::string type = "Fade";
        Vector4 color{ 0.0f, 0.0f, 0.0f, 1.0f };   // 幕の色
        std::string image;                      // Fade / Wipe / Doors: 色の代わりに画像で隠す(color が掛かる。空 = 色だけ)

        float outTime = 0.4f;                   // 隠すのにかける秒数
        float holdTime = 0.15f;                 // 隠したまま待つ秒数(この間に次のシーンを読み込む)
        float inTime = 0.4f;                    // 見せるのにかける秒数

        std::string direction = "Right";        // 進む向き: Left / Right / Up / Down
        std::string easing = "EaseInOut";       // Linear / EaseIn / EaseOut / EaseInOut
        // In(見せるとき)の動き: Continue = 同じ向きへ抜けていく / Reverse = 来た向きへ戻っていく
        std::string inMode = "Continue";

        int count = 12;                         // Blinds: 幕の本数 / Diamonds: 横に並ぶ数
        float stagger = 0.6f;                   // Blinds / Diamonds: 順番のずれ(0 = 一斉、1 に近いほど 1 つずつ)
        float centerX = 0.5f;                   // Iris: 閉じていく中心(画面の割合。0〜1)
        float centerY = 0.5f;

        static const std::vector<std::string>& Types();
        static const std::vector<std::string>& Directions();
        static const std::vector<std::string>& Easings();
        static const std::vector<std::string>& InModes();
        // その形で使う設定か(エディタで、関係ない欄を隠すため)
        bool UsesDirection() const;
        bool UsesCount() const;
        bool UsesImage() const;
        bool UsesCenter() const { return type == "Iris"; }
    };

    // 画面に描く四角 1 枚(基準解像度 1280 x 720 のピクセル)
    struct TransitionQuad {
        Vector2 center{ 0.0f, 0.0f };
        Vector2 size{ 0.0f, 0.0f };
        float rotation = 0.0f;                  // ラジアン
        float alpha = 1.0f;                     // 色の α に掛ける
        bool hole = false;                      // true: 「真ん中が丸く抜けた」画像で描く(Iris)
        bool useImage = false;                  // true: TransitionData::image で描く(uv の範囲だけ)
        Vector2 uvMin{ 0.0f, 0.0f };            // 画像の切り取り範囲(0〜1)
        Vector2 uvMax{ 1.0f, 1.0f };
    };

    class SceneTransition {
    public:
        enum class Phase { Idle, Out, Hold, In };

        static SceneTransition* Get();

        // ---- 再生 ----
        // name の遷移を流す。画面が隠れた瞬間に onCovered を呼ぶ。見つからなければ onCovered をすぐ呼んで false
        bool Play(const std::string& name, std::function<void()> onCovered);
        void Play(const TransitionData& data, std::function<void()> onCovered);
        // 再生中か(プレビューを含む)。遷移中のシーン切り替えの二重予約を防ぐのに使う
        bool IsPlaying() const { return phase_ != Phase::Idle || frozen_; }
        // 本当のシーン切り替えの遷移を流しているか(プレビューは含まない)
        bool IsSwitching() const { return static_cast<bool>(onCovered_) || (phase_ != Phase::Idle && !previewing_); }
        Phase GetPhase() const { return phase_; }

        // ---- プレビュー(エディタ用。シーンは切り替えない) ----
        //   loop    : 終わったら最初から繰り返す
        //   only    : Phase::Out / Phase::In を渡すとその部分だけ(Idle = 全部)
        void Preview(const TransitionData& data, bool loop, Phase only = Phase::Idle);
        // 止めた絵を出す(スクラブ)。phase = Out / In、progress = 0〜1
        void ShowFrozen(const TransitionData& data, Phase phase, float progress);
        void Stop();
        // 今流しているものの進み具合(0〜1。プレビュー表示用)
        float GetPhaseProgress() const;

        // ---- 毎フレーム(EGGEngine::Run が呼ぶ) ----
        void Update(float realDeltaTime);   // シーンの Update より前
        void Draw();                        // シーンと UI を描いた後(一番手前)
        void Finalize();

        // ---- ファイル ----
        static constexpr const char* kDirectory = "resources/transitions";
        static constexpr const char* kExtension = ".transition.json";
        static std::string PathOf(const std::string& name);
        static std::vector<std::string> GetNames(bool rescan = false);
        static bool Load(const std::string& name, TransitionData& out);
        static bool Save(const TransitionData& data);
        // 無ければ、よく使う遷移をいくつか作っておく
        static void CreateDefaultsIfEmpty();

        // ---- 形の計算(描画とは別。テストしやすいように公開) ----
        //   phase = Out / In、progress = その段階の進み(0〜1、イージング前)
        static void BuildQuads(const TransitionData& data, Phase phase, float progress, std::vector<TransitionQuad>& out);
        static float Ease(const std::string& easing, float t);

    private:
        SceneTransition() = default;
        void EnsureResources(size_t quadCount);
        void Advance(float dt);

        TransitionData data_;
        Phase phase_ = Phase::Idle;
        float time_ = 0.0f;
        int framesSinceCovered_ = 0;
        std::function<void()> onCovered_;
        bool previewing_ = false;
        bool loop_ = false;
        Phase only_ = Phase::Idle;
        bool frozen_ = false;
        Phase frozenPhase_ = Phase::Out;
        float frozenProgress_ = 0.0f;

        // 描画用
        std::vector<TransitionQuad> quads_;
        std::vector<std::unique_ptr<Sprite>> sprites_;
        uint32_t whiteTexture_ = 0xFFFFFFFFu;
        uint32_t holeTexture_ = 0xFFFFFFFFu;
        uint32_t imageTexture_ = 0xFFFFFFFFu;
        std::string imagePath_;
        Vector2 imageSize_{ 1.0f, 1.0f };
    };

} // namespace EGGEngine
