#pragma once
// ============================================================
// BootSplash : 起動画面 (ランチャー風)。ゲームのウィンドウとは別の小さいウィンドウを先に出す
//
//   起動すると、まずこの小さいウィンドウ (ロゴ・今やっていること・ゲージ) が出る。
//   見た目は Release の 3D ロゴの起動演出と同じ (BootSplashLogo) : 暗い部屋に黒いロゴの形が置いてあり、
//   準備が進むほど画面の外から粒子が集まってきて、ロゴがクロームになっていく。終わると光がロゴを横切る。
//   (EngineResources/Textures/Splash/ の画像が無いときは、前の卵の演出 (EggIntroAnimation)。それも無ければロゴの画像)
//   準備 (DirectX・シェーダーのコンパイル・C# スクリプトのコンパイル・最初のシーンの読み込み) が進むとゲージが伸びる。
//   全部終わると「Complete!」と出て閉じ、ゲームのウィンドウが出てくる。
//
//   ・別のスレッドで動くので、準備の途中で止まっている間も、ゲージや表示は動き続ける
//   ・ゲージの進み方は、前に起動したときの記録 (Library/BootStats.json) から割合を出す (初回はだいたい)
//   ・設定 : エディタのメニュー Project → Project Settings... の Boot Screen (プレビューもできる)
//
//   エンジンが自動で使う (EGGEngine::Initialize / SceneManager::Initialize)。ゲームのコードから呼ぶ必要は無い
// ============================================================
#include <string>

namespace EGGEngine {
namespace BootSplash {

    // 準備の段階 (ゲージはこの順に進む)
    enum class Stage { Startup, Graphics, Editor, Scripts, Scene, Count };

    // 起動画面を出す (設定で使わないなら何もしない)。ゲームのウィンドウは Finish まで隠しておく
    void Begin();
    // 出しているか
    bool IsActive();
    // ゲームのウィンドウを、作った時点では隠しておくか (起動画面 / Release の起動演出が、準備ができてから出す)
    bool KeepMainWindowHidden();
    // 段階を変える (text : 大きく出す文。例「シェーダーをコンパイル中…」)
    void SetStage(Stage stage, const std::string& text);
    // 段階の中で 1 つ進んだ (detail : 小さく出す文。読んでいるファイルなど)
    void Tick(const std::string& detail = std::string());
    // 全部終わった : 「Complete!」を見せてから閉じ、ゲームのウィンドウを出す
    void Finish();

    // エディタのプレビュー (ゲームのウィンドウはそのまま。ゲージが進むふりをして閉じる)
    void Preview();
    // 終了時の後片付け (プレビューのウィンドウが残っていれば閉じる)。EGGEngine::Finalize が呼ぶ
    void Shutdown();

} // namespace BootSplash
} // namespace EGGEngine
