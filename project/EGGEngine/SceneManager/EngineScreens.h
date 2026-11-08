#pragma once
// ============================================================
// EngineScreens : ローディング画面と、Release (exe) の起動演出
//   (エディタの起動画面は、ゲームのウィンドウとは別のウィンドウで出す : BootSplash.h)
//
//   ■エンブレムの前の画面 (Release / exe のみ。起動演出の前。最大 3 つ)
//     Project Settings の Boot Screen の preScreens。1 つずつ フェードイン → 見せる → フェードアウト (秒数は画面ごと)。
//     背景 (色 / 画像) の上に 3D モデルを置き、その上に文字を出す。フェードは、起動演出の背景の色から / へ
//     skippable の画面は、キー / クリック / パッドのボタンでフェードアウトまで飛ばせる
//     エディタ : 「エンブレム前の演出」ウィンドウで作り、Game View でプレビューする (PreviewPreScreen / HoldPreScreen)
//
//   ■起動演出 (Release / exe のみ)
//     3D ロゴ (LogoIntro3D) : 暗い部屋に黒いロゴの形だけが置いてあり、細かい粒子が集まってクロームのロゴになる。
//       データ (EngineResources/Logo3D/) が無いときは、下の卵の演出 (2D) を使う
//     真っ暗な画面に黄色い卵が出る → 横になって画面の下にコンコンと 2 回打ち付ける (ひびが入る)
//     → 横のまま持ち上がる → 目玉焼きを割るときのように殻が左右に開き、中から「EGG ENGINE」が落ちてくる (EggIntroAnimation)
//     → ロゴが消える → (真っ暗なまま最初のシーンを読む) → 暗転が明けてゲーム画面
//     演出の途中でキー / クリック / パッドのボタンを押すと、ロゴが消える所まで飛ばす
//     画像 : EngineResources/Textures/Intro/ (egg / egg_top / egg_bottom / crack1〜5 / glow / title / subtitle)
//     エディタでは Project Settings の「起動演出をプレビュー」で Game View に出せる
//
//   ■ローディング画面 (Loading Screen)
//     シーンを切り替えるとき、読み込みに showDelay 秒以上かかったら出す (すぐ読み終わるなら出さない)。
//     読み終わったら fadeOut 秒で消える。シーン遷移 (SceneTransition) と一緒に使うと、幕が閉じた後に出る
//       ・くるくる回る印 / 「Now Loading」の文字 / 進み具合のバー / ヒントの文 (tips)
//       ・進み具合は「読み込んだ画像・モデル・音の数」。2 回目からは、前にそのシーンを読んだときの数から割合を出す
//
//   ■設定 : エディタのメニュー Project → Project Settings... (resources/ProjectSettings/ProjectSettings.json)。プレビューもできる
//
//   ■仕組み
//     読み込みは今まで通り、その場で (止まって) 行う。読み込みの途中で画像・モデル・音を 1 つ読むたびに
//     Tick() が呼ばれ、前の描画から少し経っていれば、そこで 1 フレーム描いて画面に出す (止まって見えないように)
// ============================================================
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace EGGEngine {

    class Sprite;
    class LogoIntro3D;
    class Model;
    class WorldTransform;
    class Camera;
    class Light;

    class EngineScreens {
    public:
        static EngineScreens* Get();

        // ---- ローディング画面 (SceneManager がシーンを切り替えるときに呼ぶ) ----
        // sceneKey : 進み具合を覚えておくための名前 (シーンの名前やファイル)
        void BeginLoading(const std::string& sceneKey);
        void EndLoading();

        // 読み込みの途中で呼ぶ (TextureManager / Model / Audio が、1 つ読むたびに呼ぶ。detail = 読んでいるファイル)。
        // ローディング画面の読み込み中で、前の描画から少し経っていれば、1 フレーム描いて画面に出す。
        // 起動画面 (BootSplash) が出ている間は、そちらのゲージを進める
        static void Tick(const char* detail = nullptr);

        // ---- 毎フレーム (EGGEngine::Run が呼ぶ) ----
        void Update(float realDeltaTime);   // シーンの Update より前
        void Draw();                        // シーン遷移の幕よりもさらに手前に描く
        void Finalize();
        ~EngineScreens();

        // 画面を覆っているか (ローディング画面が出ている間)
        bool IsCovering() const;

        // ---- 起動演出 (Release。SceneManager::Initialize が呼ぶ) ----
        // 最初のシーンを読む前 : 卵の演出を最後まで流す (その場で描く)。終わったら画面は真っ暗
        void PlayBootIntro();
        // 最初のシーンを読み終わった後 : 暗転が明けていく (毎フレームの上に重ねる)
        void EndBootIntro();

        // ---- エディタのプレビュー (シーンは読み込まない。Game View に出る) ----
        void PreviewLoading(float seconds = 2.5f);
        void PreviewBootIntro();
        // エンブレムの前の画面を流す (index = -1 なら、有効な画面を全部順に)
        void PreviewPreScreen(int index);
        // エンブレムの前の画面を、フェードしきった状態で出し続ける (毎フレーム呼ぶ。呼ばれなくなったら消える。編集中に見ながら直す用)
        void HoldPreScreen(int index);
        bool IsPreviewingPreScreen() const { return mode_ == Mode::PreScreen; }

    private:
        EngineScreens() = default;

        enum class Mode { None, Loading, Intro, PreScreen };
        // Sync : 読み込み中 / 演出中 (その場で描く)。Black : 真っ暗なまま待つ (起動演出の後、シーンを読む間)。Overlay : 毎フレームの上に重ねる
        enum class Stage { None, Sync, Black, Overlay };

        bool ShouldShowLoading() const;
        void EnsureResources();
        void ReleaseTexts();
        // 1 フレームを描いて画面に出す (読み込み中に使う)
        void PresentFrame();
        // 今の状態の絵を、今の描画先に描く
        void Render();
        void RenderLoading(float alpha);
        // 起動演出の t 秒の絵 (blackAlpha : 後ろの暗転の濃さ)
        void RenderIntro(float t, float blackAlpha);
        bool EnsureIntroResources();
        // ロゴが消え始める / 消え終わる時刻 (3D と 2D で違う)
        float IntroHold() const;
        float IntroEnd() const;
        static bool AnySkipPressed();
        // ---- エンブレムの前の画面 ----
        // 最初のシーンを読む前 : 有効な画面を順に流す (その場で描く)
        void PlayPreScreens();
        // index の画面の文字・モデルを用意する (中身が変わっていたら作り直す。描画の途中では呼ばない)
        bool PreparePreScreen(int index);
        void ReleasePreScreen();
        // 今の画面の t 秒の絵
        void RenderPreScreen(float t);
        // 今の画面の、見えている度合い (0 〜 1。フェードイン・フェードアウト)
        float PreScreenVisibility(float t) const;
        // 次に流す有効な画面 (from 以降。無ければ -1)
        static int NextEnabledPreScreen(int from);
        // ゲームのウィンドウを見せる (最初の絵を出してから 1 回だけ)
        void ShowGameWindowOnce();
        void DrawQuad(size_t& index, uint32_t texture, float cx, float cy, float w, float h, const float color[4], float alpha,
            float rotation = 0.0f);
        double Now() const;
        // 進み具合の記録 (Library/LoadingStats.json)
        void LoadStats();
        void SaveStats();

        Mode mode_ = Mode::None;
        Stage stage_ = Stage::None;
        bool preview_ = false;
        double startTime_ = 0.0;            // 始まった時刻 (秒)
        double lastPresent_ = 0.0;          // 最後にその場で描いた時刻
        double overlayTime_ = 0.0;          // Overlay になってからの秒数 (ローディングの fadeOut / プレビュー)
        float previewLength_ = 0.0f;
        bool pendingPreview_ = false;       // プレビューを始める (テクスチャを作れる Update で始める)
        bool pendingIntroPreview_ = false;
        double introTime_ = 0.0;            // 起動演出の時間 (プレビュー / 暗転が明ける所)
        bool rendering_ = false;
        bool quitRequested_ = false;

        // 進み具合
        std::string sceneKey_;
        int loadedCount_ = 0;
        int expectedCount_ = 0;             // 前に読んだときの数 (0 = 分からない)

        // 描画に使うもの
        bool resourcesReady_ = false;
        uint32_t white_ = 0xFFFFFFFFu, dot_ = 0xFFFFFFFFu, background_ = 0xFFFFFFFFu;
        std::string backgroundPath_;
        uint32_t text_ = 0xFFFFFFFFu, tip_ = 0xFFFFFFFFu;
        float textSize_[2] = { 0.0f, 0.0f }, tipSize_[2] = { 0.0f, 0.0f };
        std::string textValue_, tipValue_;
        std::vector<std::unique_ptr<Sprite>> sprites_;
        // 起動演出の画像 (EggIntro::Image の順。Chip の所は使わない)
        uint32_t intro_[12] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
        bool introLoaded_ = false;
        // 3D ロゴの起動演出 (データがあれば使う)
        std::unique_ptr<LogoIntro3D> logo3D_;
        bool use3D_ = false;
        bool windowShown_ = false;

        // エンブレムの前の画面
        int preIndex_ = -1;                 // 今の画面 (ProjectSettings の preScreens の番号)
        double preTime_ = 0.0;              // 今の画面になってからの秒数
        bool preAll_ = false;               // プレビュー : 全部順に流す
        int pendingPrePreview_ = -2;        // プレビューを始める (-2 = なし)
        int holdRequest_ = -1;              // HoldPreScreen で頼まれた画面 (このフレーム)
        bool holding_ = false;              // HoldPreScreen で出し続けている
        struct PreScreenText { uint32_t texture = 0xFFFFFFFFu; float size[2] = { 0.0f, 0.0f }; };
        std::vector<PreScreenText> preTexts_;
        std::vector<std::unique_ptr<Model>> preModels_;
        std::vector<std::unique_ptr<WorldTransform>> preTransforms_;
        uint32_t preImage_ = 0xFFFFFFFFu;
        std::string preSignature_;          // 用意した画面の中身 (変わったら作り直す)
        std::unique_ptr<Camera> preCamera_;
        std::unique_ptr<Light> preLight_;
    };

} // namespace EGGEngine
