#pragma once
// ============================================================
// EggIntroAnimation : 起動の卵のアニメーション (どこに・どの画像を・どの大きさ / 向き / 濃さで描くか だけを計算する)
//
//   Release (exe) の起動演出 (EngineScreens) と、エディタの起動画面のウィンドウ (BootSplash) が同じ動きを使う。
//   描き方 (スプライト / GDI+) は使う側に任せる。
//
//   ■Release : 卵が出る → 横になって下へ → コン、コン (ひびが入る) → 横のまま持ち上がって震える
//              → 目玉焼きを作るときのように、横のまま殻が左右にパカッと開き、中から「EGG ENGINE」が落ちてくる
//              → 着地してつぶれて戻る (光る) → 「Made with EGGEngine」 → ロゴが消える
//   ■起動画面 : 準備の間ずっと、横になった卵がコンコン打ち付けている。進み具合に合わせてひびが少しずつ増える
//              → 準備が終わったら、持ち上がってパカッと開き、ロゴが落ちてくる
//
//   画像 : EngineResources/Textures/Intro/ の egg / egg_top / egg_bottom / crack1〜5 / glow / title / subtitle (.png)
//          (Chip は画像なし。殻のかけらの小さな点)
// ============================================================
#include <vector>

namespace EGGEngine {
namespace EggIntro {

    enum Image { kEgg, kEggTop, kEggBottom, kCrack1, kCrack2, kCrack3, kCrack4, kCrack5, kGlow, kTitle, kSubtitle, kChip, kImageCount };
    // 画像のファイル名 (拡張子なし。Chip は nullptr)
    const char* FileName(Image image);
    constexpr const char* kDirectory = "EngineResources/Textures/Intro/";

    // 描く物 1 つ (描く順番に並ぶ)
    struct Item {
        Image image;
        float cx, cy;           // 中心
        float w, h;             // 大きさ
        float rotation;         // 度 (時計回り)
        float alpha;
    };

    // ---- Release の起動演出 (1280 x 720 の画面) ----
    constexpr float kReleaseHold = 4.7f;    // ロゴが消え始める時刻 (飛ばすとここへ)
    constexpr float kReleaseEnd = 5.3f;     // ロゴが消え終わる時刻
    void Release(float t, std::vector<Item>& out);

    // ---- 起動画面のウィンドウ (640 x 360) ----
    //   t : 起動画面が出てからの秒数 / progress : 準備の進み具合 (0〜1。ひびの数) / completeTime : 準備が終わった時刻 (まだなら < 0)
    void Splash(float t, float progress, float completeTime, std::vector<Item>& out);
    // 準備が終わってから、ロゴが落ちて着地するまでの秒数
    float SplashCompleteLength();

} // namespace EggIntro
} // namespace EGGEngine
