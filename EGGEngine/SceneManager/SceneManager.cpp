#include "SceneManager.h"
#include"EGGEngine/Editor/Editor.h"
#include"EGGEngine/TileMap/TileMap.h"
#ifdef _DEBUG
#include "EGGEngine/Editor/SceneSwitcher.h"
#endif

// ---- シーンのインクルードはここにまとめる ----
#include "GameScene.h"
#include "CG3Scene.h"
#include "TRScene.h"
#include"CG2ExamScene.h"
#include"TestScene.h"
#include"AL3ActionXY2D.h"
// --------------------------------------------

using namespace EGGEngine;

namespace {

    // ── シーン表 ──────────────────────────────────────────────
    // ファクトリ(CreateScene)とエディタの「Scene」メニューの両方がこの表を使う。
    // 新しいシーンを追加したら、include と、この表に1行足すだけ。
    struct SceneEntry {
        SceneID id;
        const char* name;                       // エディタのメニューに出す名前
        std::unique_ptr<IScene>(*create)();
    };

    template <class T>
    std::unique_ptr<IScene> MakeScene() { return std::make_unique<T>(); }

    const SceneEntry kSceneTable[] = {
        { SceneID::CG3,   "CG3",   &MakeScene<CG3Scene> },
        { SceneID::Test,   "Test",   &MakeScene<TestScene> },
        { SceneID::Action2DXY,   "Action2DXY",   &MakeScene<AL3ActionXY2D> },
    };

} // namespace

    SceneManager* SceneManager::GetInstance() {
        static SceneManager instance;
        return &instance;
    }

    void SceneManager::Initialize(SceneID initialScene) {
#ifdef _DEBUG
        // エディタ(メニューバー)にシーン一覧と切り替え要求の呼び出し先を渡す
        std::vector<SceneSwitcher::SceneInfo> list;
        for (const auto& entry : kSceneTable) {
            list.push_back({ entry.id, entry.name });
        }
        SceneSwitcher::GetInstance()->SetScenes(
            std::move(list),
            [](SceneID id) { SceneManager::GetInstance()->RequestChange(id); });
#endif

        currentScene_ = CreateScene(initialScene);
        currentScene_->Initialize();

#ifdef _DEBUG
        SceneSwitcher::GetInstance()->SetCurrent(initialScene);
        Editor::GetInstance()->OnSceneChanged(initialScene);
#endif
    }


    void SceneManager::Update(float time) {
        // ── フレーム先頭で切り替えチェック ──────────────────────
        if (nextScene_ != SceneID::None) {
            currentScene_->Finalize();
            currentScene_.reset();                  // 旧シーンを先に破棄(Player などが TileMap を参照しているため)
            TileMap::GetInstance()->Finalize();     // シーン固有の状態(登録・配置・モデル)を全部捨てる
            currentScene_ = CreateScene(nextScene_);
            currentScene_->Initialize();
#ifdef _DEBUG
            SceneSwitcher::GetInstance()->SetCurrent(nextScene_);
            Editor::GetInstance()->OnSceneChanged(nextScene_);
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
        for (const auto& entry : kSceneTable) {
            if (entry.id == id) return entry.create();
        }
        return nullptr;
    }