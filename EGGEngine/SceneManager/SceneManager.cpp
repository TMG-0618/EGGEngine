#include "SceneManager.h"
#include"EGGEngine/Editor/Editor.h"

// ---- シーンのインクルードはここにまとめる ----
#include "GameScene.h"
#include "CG3Scene.h"
#include "TRScene.h"
#include"CG2ExamScene.h"
#include"AL3Exam2.h"
#include"AL3Exam2Title.h"
#include"AL3Exam2Clear.h"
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

    void SceneManager::Update() {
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

        currentScene_->Update();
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
        case SceneID::Game:   return std::make_unique<GameScene>();

        case SceneID::CG3:  return std::make_unique<CG3Scene>();

        case SceneID::TR:   return std::make_unique<TRScene>();
        case SceneID::CG2Exam:   return std::make_unique<CG2ExamScene>();
        case SceneID::AL3Exam2:   return std::make_unique<AL3Exam2>();
        case SceneID::AL3Exam2Title:   return std::make_unique<AL3Exam2Title>();
        case SceneID::AL3Exam2Clear:   return std::make_unique<AL3Exam2Clear>(); 
        default:
            return nullptr;
        }
    }
