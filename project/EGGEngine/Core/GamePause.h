#pragma once
// ============================================================
// GamePause.h : ゲームの一時停止(ポーズ)の状態
//
//   ポーズ中かどうかは、SceneObjectManager が毎フレーム決める:
//     「mode = Pause の UIScreen(ポーズメニューなど)が表示されている」間がポーズ中。
//   コードで動かしているシーンは、IsGamePaused()(または PlayMode.h の IsGameRunning())を見て、
//   Player などの更新を止める。
// ============================================================

namespace EGGEngine {

    namespace GamePause {
        inline bool& Flag() {
            static bool paused = false;
            return paused;
        }
    }

    // 今ポーズ中か
    inline bool IsGamePaused() { return GamePause::Flag(); }

    // ---- エディタの一時停止(Game View の ⏸ ボタン)----
    //   ゲーム内のポーズ(上)とは別物。エディタで Play 中に、ゲーム全体(UI の操作も含む)を止める。
    //   ⏭(1コマ送り)を押すと、止めたまま 1 フレームだけ進む
    namespace EditorPause {
        inline bool& Flag() {
            static bool paused = false;
            return paused;
        }
        inline int& StepFrames() {
            static int frames = 0;
            return frames;
        }
        // 1 フレームの終わりに呼ぶ(1コマ送りを使い切る)。SceneManager::Update の最後で呼んでいる
        inline void EndFrame() {
            if (StepFrames() > 0) --StepFrames();
        }
    }

    // エディタの一時停止で止まっているか(1コマ送り中のフレームは false)
    inline bool IsEditorPaused() { return EditorPause::Flag() && EditorPause::StepFrames() == 0; }

} // namespace EGGEngine
