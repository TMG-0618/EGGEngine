#pragma once
// ============================================================
// DataScene : シーンデータ(*.scene.json)だけで動くシーン
//
//   コードを書かずに、エディタで置いたオブジェクト・コンポーネント・UI だけでシーンを作るためのもの。
//   タイトル画面やリザルト画面のように「UI を並べてボタンで次へ進む」だけのシーンに向いている。
//
//   ・作り方 : エディタの Project ウィンドウの「+」→ Scene。ダブルクリックで開く
//   ・開くファイルは SceneManager::GetDataScenePath() から受け取る
//   ・このシーン専用の処理が要るようになったら、BossFightGameScene のように専用のクラスを作り、
//     同じシーンファイルを読み込めばよい
// ============================================================
#include <memory>
#include <string>

#include "EGGEngine/Core/EGGEngine.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneObjectManager.h"

namespace EGGEngine {

    class DataScene : public IScene {
    public:
        DataScene() = default;
        ~DataScene() override = default;

        void Initialize() override;
        void Update(float time) override;
        void Draw() override;
        void Finalize() override;

    private:
        std::string sceneFile_;
        std::unique_ptr<Camera> camera_;
        std::unique_ptr<DebugCamera> debugCamera_;
        std::unique_ptr<Light> light_;
        SceneData sceneData_;
        SceneObjectManager sceneObjects_;
        bool debugCameraActive_ = false;
    };

} // namespace EGGEngine
