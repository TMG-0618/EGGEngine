#pragma once

// シーンの種類。シーンは全部シーンデータ (resources 以下の *.scene.json) から読む。
// エディタの Project ウィンドウの「+」→ Scene で作る。どのファイルを開くかは SceneManager が持つ
enum class SceneID {
    None,
    Data,
};