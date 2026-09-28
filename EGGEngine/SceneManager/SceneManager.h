#pragma once
#include <memory>
#include "IScene.h"
#include "SceneID.h"

namespace EGGEngine {

    class SceneManager {
    public:
        // シングルトン
        static SceneManager* GetInstance();

        // 初期シーンを指定して起動
        void Initialize(SceneID initialScene);

        // Update冒頭で切り替えチェック → 現シーンのUpdate呼び出し
        void Update(float time);

        // 現シーンのDraw呼び出し
        void Draw();

        void DrawImGui();

        // 終了処理
        void Finalize();

        // 任意のタイミングで呼ぶ。次フレーム先頭で切り替わる
        void RequestChange(SceneID id);

    private:
        SceneManager() = default;
        ~SceneManager() = default;
        SceneManager(const SceneManager&) = delete;
        SceneManager& operator=(const SceneManager&) = delete;

        // IDからシーンインスタンスを生成するファクトリ
        std::unique_ptr<IScene> CreateScene(SceneID id);

        std::unique_ptr<IScene> currentScene_ = nullptr;
        SceneID                 nextScene_ = SceneID::None; // None = 切り替えなし
    };

} // namespace EGGEngine