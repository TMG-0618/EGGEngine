#include "SceneManager.h"
#include "EGGEngine/Audio/Audio.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include "DataScene.h"
#include "SceneTransition.h"
#include "EngineScreens.h"
#include "EGGEngine/Core/BootSplash.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/Core/GamePause.h"
#include "EGGEngine/SceneData/SceneData.h"
#include"EGGEngine/Editor/Editor.h"
#include"EGGEngine/TileMap/TileMap.h"
#ifdef EGG_EDITOR
#include "EGGEngine/Editor/SceneSwitcher.h"
#include "EGGEngine/Editor/SceneEditor.h"
#endif

// ---- シーンのインクルードはここにまとめる ----
#include "CG3Scene.h"
#include "TRScene.h"
#include"CG2ExamScene.h"
#include"TestScene.h"
#include"AL3ActionXY2D.h"
// --------------------------------------------

using namespace EGGEngine;

namespace EGGEngine { bool IsEditorVisible(); }   // EGGEngine.cpp (F12 でエディタを隠しているか)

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
        { SceneID::CG2Exam,   "CG2Exam",   &MakeScene<CG2ExamScene> },
        { SceneID::Test,   "Test",   &MakeScene<TestScene> },
        { SceneID::Action2DXY,   "Action2DXY",   &MakeScene<AL3ActionXY2D> },
    };

} // namespace

SceneManager* SceneManager::GetInstance() {
    static SceneManager instance;
    return &instance;
}

void SceneManager::InitializeWithProjectSettings(SceneID fallbackScene) {
    const ProjectSettings& settings = ProjectSettings::Get();
    bool useStartScene = !settings.startScene.empty();
#ifdef EGG_EDITOR
    useStartScene = useStartScene && settings.useStartSceneInEditor;
#endif
    SceneID id = fallbackScene;
    std::string dataScenePath;
    if (useStartScene && !ResolveScene(settings.startScene, settings.startScenePath, id, dataScenePath)) {
        std::printf("[SceneManager] start scene not found: %s\n", settings.startScene.c_str());
        id = fallbackScene;
        dataScenePath.clear();
    }
    Initialize(id, dataScenePath);
}

void SceneManager::Initialize(SceneID initialScene, const std::string& dataScenePath) {
#ifdef EGG_EDITOR
    // エディタ(メニューバー)にシーン一覧と切り替え要求の呼び出し先を渡す
    std::vector<SceneSwitcher::SceneInfo> list;
    for (const auto& entry : kSceneTable) {
        list.push_back({ entry.id, entry.name });
    }
    SceneSwitcher::GetInstance()->SetScenes(
        std::move(list),
        [](SceneID id, const std::string& dataScenePath) { SceneManager::GetInstance()->CommitChange(id, dataScenePath); });
#endif

#ifndef EGG_EDITOR
    // Release : 起動演出 (真っ暗な画面で卵が割れてロゴ)。終わると真っ暗なまま、最初のシーンを読む
    EngineScreens::Get()->PlayBootIntro();
#endif
    // 起動画面 (別ウィンドウ) : 最初のシーンの読み込みもゲージに入れる
    BootSplash::SetStage(BootSplash::Stage::Scene, "シーンを読み込み中…");
    currentDataPath_ = (initialScene == SceneID::Data) ? dataScenePath : std::string();
    currentScene_ = CreateScene(initialScene);
    currentId_ = initialScene;
    currentScene_->Initialize();

#ifdef EGG_EDITOR
    SceneSwitcher::GetInstance()->SetCurrent(initialScene, currentDataPath_);
    Editor::GetInstance()->OnSceneChanged(initialScene);
#endif
    // 準備が全部終わった : 起動画面に「Complete!」を出して閉じ、ゲームのウィンドウを出す
    BootSplash::Finish();
    // Release : 暗転が明けてゲーム画面へ
    EngineScreens::Get()->EndBootIntro();
    // 念のため (起動演出の画像が無かったときなど)、ゲームのウィンドウが隠れたままにならないように
    if (HWND hwnd = WindowApp::GetInstance()->GetHwnd(); hwnd && !IsWindowVisible(hwnd)) {
        ShowWindow(hwnd, SW_SHOW);
        SetForegroundWindow(hwnd);
    }
}

void SceneManager::Update(float time) {
    // ── ゲーム中(UI のボタンなど)から予約された切り替え ─────────
    // シーンの Update の外であるここで処理する(Play の停止などを安全に行うため)
    if (gameRequest_ != SceneID::None) {
        const SceneID requested = gameRequest_;
        const std::string requestedPath = gameRequestPath_;
        gameRequest_ = SceneID::None;
        gameRequestPath_.clear();
#ifdef EGG_EDITOR
        // エディタ表示中は Scene メニューと同じ道を通す(Play 停止 → 未保存の変更があれば確認ダイアログ)
        // どちらの場合も、Play 中だったなら切り替え先でも Play を続ける
        if (EGGEngine::IsEditorVisible()) {
            SceneSwitcher::GetInstance()->RequestFromGame(requested, requestedPath);
        } else {
            SceneSwitcher::GetInstance()->KeepPlayingAfterSwitch();
            CommitChange(requested, requestedPath);
        }
#else
        CommitChange(requested, requestedPath);
#endif
    }

    // ── フレーム先頭で切り替えチェック ──────────────────────
    if (nextScene_ != SceneID::None) {
        // ローディング画面 : 読み込みに時間がかかったら出す (前のシーンの片付けから、新しいシーンの読み込みまで)
        EngineScreens::Get()->BeginLoading(nextScene_ == SceneID::Data ? nextDataPath_ : "scene:" + std::to_string(static_cast<int>(nextScene_)));
        currentScene_->Finalize();
        ReleaseEditorReferences();              // 破棄するシーンの物を、エディタが指したままにしない
        Audio::GetInstance()->StopSceneSounds(); // 前のシーンの音を止める (keepOnSceneChange の音は続ける)
        currentScene_.reset();                  // 旧シーンを先に破棄(Player などが TileMap を参照しているため)
        TileMap::GetInstance()->Finalize();     // シーン固有の状態(登録・配置・モデル)を全部捨てる
        // データシーンは、どのファイルを開くかを先に決めておく(DataScene::Initialize が読む)
        currentDataPath_ = (nextScene_ == SceneID::Data) ? nextDataPath_ : std::string();
        currentScene_ = CreateScene(nextScene_);
        currentId_ = nextScene_;
        currentScene_->Initialize();
        EngineScreens::Get()->EndLoading();
#ifdef EGG_EDITOR
        SceneSwitcher::GetInstance()->SetCurrent(nextScene_, currentDataPath_);
        Editor::GetInstance()->OnSceneChanged(nextScene_);
#endif
        nextScene_ = SceneID::None;
        nextDataPath_.clear();
    }
    // ────────────────────────────────────────────────────────

    currentScene_->Update(time);
    EditorPause::EndFrame();    // エディタの1コマ送り(⏭)は、この1フレームで使い切る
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
        ReleaseEditorReferences();
        currentScene_.reset();
    }
}

// シーンが Initialize でエディタに渡した物(SceneData・カメラ)を、シーンを破棄する前に外す。
// 各シーンの Finalize で ClearScene を呼び忘れていても、ここで必ず外れるようにしておく
// (外さないと、次のシーンで Hierarchy / Inspector が破棄済みの SceneData を読んで落ちる)。
// ※シーンがまだ生きている間(Finalize の後、破棄の前)に呼ぶこと。ClearScene が Play を止めるときに
//   シーンの SceneObjectManager を使うため
void SceneManager::ReleaseEditorReferences() {
#ifdef EGG_EDITOR
    SceneEditor::GetInstance()->ClearScene();
    Editor::GetInstance()->SetGameViewCamera(nullptr);
    Editor::GetInstance()->SetDebugCamera(nullptr);
#endif
}

// コードからの切り替えは、全部「ゲーム中からの切り替え」と同じ道を通す
// (エディタで Play 中なら、切り替え先も Play のまま始まる。未保存の変更があれば確認が出る)
void SceneManager::RequestChange(SceneID id) {
    RequestGameChange(id, std::string(), std::string());
}

void SceneManager::RequestChange(SceneID id, const std::string& dataScenePath) {
    RequestGameChange(id, (id == SceneID::Data) ? dataScenePath : std::string(), std::string());
}

void SceneManager::CommitChange(SceneID id, const std::string& dataScenePath) {
    nextScene_ = id; // 即時切り替えはせずフラグを立てるだけ(次フレームの先頭で切り替わる)
    nextDataPath_ = (id == SceneID::Data) ? dataScenePath : std::string();
}

std::vector<std::string> SceneManager::GetCodeSceneNames() {
    std::vector<std::string> names;
    for (const auto& entry : kSceneTable) names.push_back(entry.name);
    return names;
}

std::vector<std::string> SceneManager::GetSceneNames() {
    std::vector<std::string> names = GetCodeSceneNames();
    for (const auto& scene : GetDataScenes()) names.push_back(scene.name);
    return names;
}

bool SceneManager::ResolveScene(const std::string& name, const std::string& pathHint, SceneID& outId, std::string& outPath) {
    // pathHint があるのはデータシーンとして選ばれたもの。そのファイルが今もあれば、それを使う
    std::error_code ec;
    if (!pathHint.empty() && IsDataSceneFile(pathHint) && std::filesystem::is_regular_file(pathHint, ec)) {
        outId = SceneID::Data;
        outPath = pathHint;
        return true;
    }
    if (name.empty()) return false;
    // コードで作ったシーン(シーン表)を先に探し、無ければデータシーンから名前で探す
    if (pathHint.empty()) {
        for (const auto& entry : kSceneTable) {
            if (name == entry.name) {
                outId = entry.id;
                outPath.clear();
                return true;
            }
        }
    }
    for (const auto& scene : GetDataScenes(true)) {
        if (name == scene.name) {
            outId = SceneID::Data;
            outPath = scene.path;
            return true;
        }
    }
    return false;
}

void SceneManager::RequestRestartFromGame(const std::string& transition) {
    if (currentId_ == SceneID::None) return;
    RequestGameChange(currentId_, currentDataPath_, transition);
}

void SceneManager::RequestChangeByName(const std::string& name) {
    RequestChangeByName(name, std::string());
}

void SceneManager::RequestChangeByName(const std::string& name, const std::string& transition) {
    SceneID id = SceneID::None;
    std::string path;
    if (ResolveScene(name, std::string(), id, path)) {
        RequestGameChange(id, path, transition);
        return;
    }
    std::printf("[SceneManager] scene not found: %s\n", name.c_str());
}

void SceneManager::RequestGameChange(SceneID id, const std::string& path, const std::string& transition) {
    SceneTransition* fade = SceneTransition::Get();
    if (fade->IsSwitching()) return;     // 遷移の途中(もう切り替えが決まっている)
    if (transition.empty() || transition == "None") {
        gameRequest_ = id;
        gameRequestPath_ = path;
        return;
    }
    // 画面が隠れきったら予約する(見つからない遷移なら、すぐ呼ばれる = 遷移なし)
    fade->Play(transition, [this, id, path]() {
        gameRequest_ = id;
        gameRequestPath_ = path;
    });
}

void SceneManager::RequestChangeWithTransition(SceneID id, const std::string& transition, const std::string& dataScenePath) {
    RequestGameChange(id, (id == SceneID::Data) ? dataScenePath : std::string(), transition);
}

// ── データシーン ─────────────────────────────────────────
bool SceneManager::IsDataSceneFile(const std::string& path) {
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string extension = kDataSceneExtension;
    return lower.size() > extension.size() &&
        lower.compare(lower.size() - extension.size(), extension.size(), extension) == 0;
}

std::string SceneManager::DataSceneName(const std::string& path) {
    std::string name = std::filesystem::path(path).filename().string();
    if (IsDataSceneFile(name)) name.erase(name.size() - std::string(kDataSceneExtension).size());
    return name;
}

std::vector<SceneManager::DataSceneInfo> SceneManager::GetDataScenes(bool rescan) {
    // Inspector が毎フレーム呼ぶので、フォルダを探すのは数秒に1回だけにする
    static std::vector<DataSceneInfo> cache;
    static std::chrono::steady_clock::time_point lastScan;
    static bool scanned = false;

    const auto now = std::chrono::steady_clock::now();
    if (!scanned || rescan || now - lastScan > std::chrono::seconds(2)) {
        scanned = true;
        lastScan = now;
        cache.clear();
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it("resources", ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string path = it->path().generic_string();
            if (IsDataSceneFile(path)) cache.push_back({ DataSceneName(path), path });
        }
        std::sort(cache.begin(), cache.end(), [](const DataSceneInfo& a, const DataSceneInfo& b) { return a.name < b.name; });
    }
    return cache;
}

std::string SceneManager::CreateDataScene(const std::string& directory, const std::string& name) {
    // ファイル名に使えない文字を取り除く
    std::string base;
    for (const char c : name) {
        if (std::string("\\/:*?\"<>|").find(c) == std::string::npos) base += c;
    }
    while (!base.empty() && (base.back() == ' ' || base.back() == '.')) base.pop_back();
    if (base.empty()) base = "NewScene";

    std::error_code ec;
    const std::filesystem::path folder = directory.empty() ? std::filesystem::path("resources/scenes") : std::filesystem::path(directory);
    std::filesystem::create_directories(folder, ec);

    // 同じ名前があれば 001, 002 … を付ける
    std::filesystem::path file = folder / (base + kDataSceneExtension);
    for (int number = 1; number < 1000 && std::filesystem::exists(file, ec); ++number) {
        char suffix[16];
        std::snprintf(suffix, sizeof(suffix), "%03d", number);
        file = folder / (base + suffix + kDataSceneExtension);
    }
    if (std::filesystem::exists(file, ec)) return std::string();

    // 最初から置いておく物: ゲーム用のカメラ1つ(無いとゲーム中の視点が決まらないため)
    SceneData data;
    const uint32_t cameraId = data.AddNamed("Camera", "", Vector3{ 0.0f, 2.0f, -10.0f });
    if (SceneObjectData* camera = data.Find(cameraId)) {
        camera->components.push_back({ "CameraComponent", nlohmann::json{ { "cameraIndex", 0 }, { "isStarting", true } } });
    }
    const std::string path = file.generic_string();
    if (!data.SaveToFile(path)) return std::string();
    GetDataScenes(true);    // 一覧をすぐ更新する
    return path;
}

// ── シーンのファクトリ ────────────────────────────────────
// 上の kSceneTable から探して生成する
std::unique_ptr<IScene> SceneManager::CreateScene(SceneID id) {
    if (id == SceneID::Data) return std::make_unique<DataScene>();
    for (const auto& entry : kSceneTable) {
        if (entry.id == id) return entry.create();
    }
    return nullptr;
}
