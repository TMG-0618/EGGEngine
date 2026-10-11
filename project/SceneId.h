#pragma once

// シーンの種類を追加するときはここに足す
enum class SceneID {
    None,
    CG3,
    CG2Exam,
    Test,
    Action2DXY,

    // シーンデータ(resources 以下の *.scene.json)だけで動くシーン。
    // エディタの Project ウィンドウの「+」→ Scene で作る。どのファイルを開くかは SceneManager が持つ
    Data,
};