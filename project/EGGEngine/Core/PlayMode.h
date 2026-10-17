#pragma once
// ============================================================
// PlayMode.h : コードで動かすシーン(GameScene など)を、エディタの Play / Stop に対応させる
//
//   使い方(シーン側だけ。Player などのクラスは変えなくてよい)
//     #include "EGGEngine/Core/PlayMode.h"
//
//     void GameScene::Initialize() {
//         ...
//         EGGEngine::EnablePlayStop();            // Stop したらシーンを最初から作り直す
//     }
//     void GameScene::Update(float time) {
//         (カメラ・エディタ用の処理)
//         if (!EGGEngine::IsGameRunning()) return; // Stop 中はゲームを止めておく
//         (Player などの更新)
//     }
//
//   エディタ (Debug)
//     Play : ゲームが動き始める
//     Stop : シーンを Initialize からやり直す(体力・位置などがコードの初期値に戻る)。
//            Hierarchy などで編集中だった配置(未保存のものも)はそのまま残る
//     ※F12 でエディタを隠している間は、Play していなくてもゲームを動かす
//   exe (Release) : いつも動く(EnablePlayStop は何もしない)
//   ポーズ中(mode = Pause の UIScreen が開いている間)は、どちらでも IsGameRunning() が false になる
//   エディタの一時停止(Game View の ⏸)中も false(⏭ の1コマ送りのフレームだけ true)
// ============================================================
#include "EGGEngine/Core/GamePause.h"
#ifdef EGG_EDITOR
#include "EGGEngine/Editor/SceneEditor.h"
#endif

namespace EGGEngine {

#ifdef EGG_EDITOR
    bool IsEditorVisible();     // EGGEngine.cpp (F12 でエディタを隠しているか)
#endif

    // ゲームの処理を動かしてよいか(ポーズ中は false)
    inline bool IsGameRunning() {
        if (IsGamePaused() || IsEditorPaused()) return false;
#ifdef EGG_EDITOR
        return SceneEditor::GetInstance()->IsPlaying() || !IsEditorVisible();
#else
        return true;
#endif
    }

    // このシーンを Play / Stop に対応させる(Stop でシーンを最初から作り直す)。シーンの Initialize から呼ぶ
    inline void EnablePlayStop() {
#ifdef EGG_EDITOR
        SceneEditor::GetInstance()->SetRestartOnStop(true);
#endif
    }

} // namespace EGGEngine
