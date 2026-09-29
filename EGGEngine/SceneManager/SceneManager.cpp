#include "SceneManager.h"
#include"EGGEngine/Editor/Editor.h"

// ---- シーンのインクルードはここにまとめる ----
#include"TitleScene.h"
#include "GameScene.h"
#include"ResultScene.h"
#include "CG3Scene.h"
#include "TRScene.h"
#include"CG2ExamScene.h"
#include"TestScene.h"
// --------------------------------------------

using namespace EGGEngine;

    SceneManager* SceneManager::GetInstance() {
        static SceneManager instance;
        return &instance;
    }

    void SceneManager::Initialize(SceneID initialScene) {
        currentScene_ = CreateScene(initialScene);
        currentScene_->Initialize();

#ifdef _DEBUG
        Editor::GetInstance()->OnSceneChanged(initialScene); // ← 追加
#endif
    }

    void SceneManager::Update(float time) {
        // ── フレーム先頭で切り替えチェック ──────────────────────
        if (nextScene_ != SceneID::None) {
            currentScene_->Finalize();
            currentScene_ = CreateScene(nextScene_);
            currentScene_->Initialize();
#ifdef _DEBUG
            Editor::GetInstance()->OnSceneChanged(nextScene_); // ← 追加
#endif
            nextScene_ = SceneID::None;
        }
        // ────────────────────────────────────────────────────────

        currentScene_->Update(time);
    }

    void SceneManager::Draw() {
        currentScene_->Draw();
    }

    void SceneManager::DrawImGui() {
        currentScene_->DrawImGui();
    }

    void SceneManager::Finalize() {
        if (currentScene_) {
            currentScene_->Finalize();
            currentScene_.reset();
        }
    }

    void SceneManager::RequestChange(SceneID id) {
        nextScene_ = id; // 即時切り替えはせずフラグを立てるだけ
    }

    // ── シーンのファクトリ ────────────────────────────────────
    // 新しいシーンを追加したら case を1行足すだけ
    std::unique_ptr<IScene> SceneManager::CreateScene(SceneID id) {
        switch (id) {
        case SceneID::Title:  return std::make_unique<TitleScene>();
        case SceneID::Game:   return std::make_unique<GameScene>();
        case SceneID::Result:   return std::make_unique<ResultScene>();

        case SceneID::CG3:  return std::make_unique<CG3Scene>();

        case SceneID::TR:   return std::make_unique<TRScene>();
        case SceneID::CG2Exam:   return std::make_unique<CG2ExamScene>();
        case SceneID::Test:            return std::make_unique<TestScene>();
        default:
            return nullptr;
        }
    }
