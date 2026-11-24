#include "DataScene.h"

#include <cstdio>

#include "EGGEngine/Component/BuiltinComponents.h"
#ifdef EGG_EDITOR
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Editor/CameraViewWindow.h"
#endif

namespace EGGEngine {

    void DataScene::Initialize() {
        RegisterBuiltinComponents();

        camera_ = std::make_unique<Camera>();
        camera_->Initialize();
        camera_->translate = { 0.0f, 2.0f, -10.0f };
        debugCamera_ = std::make_unique<DebugCamera>();
        debugCamera_->Initialize();
        light_ = std::make_unique<Light>();
        light_->Initialize();

        // 開くファイルは、切り替えを頼んだ側が SceneManager に渡している
        sceneFile_ = SceneManager::GetInstance()->GetDataScenePath();
        if (sceneFile_.empty() || !sceneData_.LoadFromFile(sceneFile_)) {
            // 読めなくても空のシーンとして開く(エディタで作り直して保存できるように)
            std::printf("[DataScene] could not load scene file: %s\n", sceneFile_.c_str());
            sceneData_ = SceneData{};
        }
        sceneObjects_.Sync(sceneData_);

#ifdef EGG_EDITOR
        SceneEditor::GetInstance()->SetScene(&sceneData_, &sceneObjects_, sceneFile_);
        Editor::GetInstance()->SetGameViewCamera(camera_.get());
        Editor::GetInstance()->SetDebugCamera(debugCamera_.get());
        CameraViews::SetSource(&sceneObjects_, light_.get(), camera_.get());     // Camera View ウィンドウが描くシーン
#else
        // Release にはエディタが無いので、最初から Play 状態(コンポーネント実行開始)
        sceneObjects_.StartPlay(sceneData_);
#endif
    }

    void DataScene::Update(float time) {
        // 雨で濡れた見た目 (Rain コンポーネント) : 前のフレームに決めた値を、このシーンのカメラで送る
        camera_->weather = sceneObjects_.GetWeatherGpu();
        camera_->puddles = sceneObjects_.GetPuddleSetGpu();
        // ---- カメラ ----
        // ゲーム用カメラ : Play 中(Release は常時)、CameraComponent があればその姿勢・画角を使う
        // デバッグカメラ : F1 で切り替え(Debug のみ)。有効な間は常にこちらが優先
#ifdef EGG_EDITOR
        if (Input::GetInstance()->IsKeyTriggered(DIK_F1)) debugCameraActive_ = !debugCameraActive_;
        // シーンのビュー右上の軸を触ったら、デバッグカメラに切り替える (軸の向きから見る / 回す)
        if (debugCamera_->TakeActivateRequest()) debugCameraActive_ = true;
        debugCamera_->SetActive(debugCameraActive_);
        if (debugCameraActive_) {
            debugCamera_->Update();
            camera_->viewMatrix = debugCamera_->GetCamera().GetViewMatrix();
            camera_->projectionMatrix = debugCamera_->GetCamera().GetProjectionMatrix();
            camera_->occlusion = CameraOcclusionGpu{};     // デバッグカメラでは、追う相手の前の物を透かさない
            camera_->TransferMatrix();
        } else if (!sceneObjects_.ApplyActiveCamera(*camera_)) {
            camera_->UpdateMatrix();
            camera_->TransferMatrix();
        }
#else
        if (!sceneObjects_.ApplyActiveCamera(*camera_)) {
            camera_->UpdateMatrix();
            camera_->TransferMatrix();
        }
#endif

        // コンポーネントを動かし(Play 中のみ)、データ → 実体(モデル・UI)を同期する
        sceneObjects_.UpdateComponents(time);
        sceneObjects_.Sync(sceneData_);
    }

    void DataScene::Draw() {
        sceneObjects_.Draw(*camera_, *light_);
    }

    void DataScene::Finalize() {
#ifdef EGG_EDITOR
        SceneEditor::GetInstance()->ClearScene();   // 破棄済みの SceneData を指さないように
        CameraViews::ClearSource();
#endif
        sceneObjects_.Clear();
    }

} // namespace EGGEngine
