#pragma once
#include <memory>
#include <string>
#include <vector>
#include "IScene.h"
#include "SceneID.h"

namespace EGGEngine {

    class SceneManager {
    public:
        // シングルトン
        static SceneManager* GetInstance();

        // 初期シーンを指定して起動(データシーンから始める場合は SceneID::Data とファイルパスを渡す)
        void Initialize(SceneID initialScene, const std::string& dataScenePath = std::string());

        // Project Settings(resources/ProjectSettings/ProjectSettings.json)の Start Scene から起動する。
        //   Release ビルド(exe) : Start Scene が設定されていればそれ
        //   Debug ビルド(エディタ): 設定で「エディタの起動時も Start Scene から始める」がオンのときだけ Start Scene
        //   使わない / 見つからないときは、resources のシーンデータ (*.scene.json) の名前順で最初の物 (DemoScene があればそれ)。
        //   シーンデータが 1 つも無ければ空のシーン。fallbackScene は互換のため残している (SceneID::Data を渡す)
        void InitializeWithProjectSettings(SceneID fallbackScene);

        // 最初に開くシーンのファイル。useStartScene なら Project Settings の Start Scene、
        // 使わない / 見つからないときはシーンデータの最初の物 (DemoScene があればそれ)。シーンデータが無ければ空
        static std::string StartScenePath(bool useStartScene = true);

        // Update冒頭で切り替えチェック → 現シーンのUpdate呼び出し
        void Update(float time);

        // 現シーンのDraw呼び出し
        void Draw();

        void DrawImGui();

        // 終了処理
        void Finalize();

        // 任意のタイミングで呼ぶ。次フレーム先頭で切り替わる。
        // エディタで Play 中に呼ぶと、切り替え先も Play のまま始まる(RequestChangeByName と同じ道を通る)
        void RequestChange(SceneID id);

        // ============================================================
        // データシーン : コードを書かずに、シーンデータ(*.scene.json)だけで作るシーン
        //   中身は DataScene が読み込んで動かす(配置したオブジェクト・コンポーネント・UI がそのまま動く)。
        //   エディタの Project ウィンドウの「+」→ Scene で作成し、ダブルクリックで開く。
        //   名前(ファイル名から .scene.json を除いたもの)は、UIButton の scene の選択肢にも出る。
        // ============================================================
        static constexpr const char* kDataSceneExtension = ".scene.json";

        struct DataSceneInfo {
            std::string name;       // 例: "BossFightTitle"
            std::string path;       // 例: "resources/scenes/BossFightTitle.scene.json"
        };
        // resources 以下にあるデータシーンの一覧(名前順)。数秒ごとに探し直す。rescan = true ですぐ探し直す
        static std::vector<DataSceneInfo> GetDataScenes(bool rescan = false);
        // path がデータシーンのファイル(*.scene.json)か
        static bool IsDataSceneFile(const std::string& path);
        // データシーンのファイル名から、表示用の名前を取り出す
        static std::string DataSceneName(const std::string& path);
        // 新しいデータシーンのファイルを directory に作る(カメラを1つ置いた状態)。
        // 同じ名前のファイルが既にあれば、末尾に 001, 002 … を付ける。作ったファイルのパスを返す(失敗時は空)
        static std::string CreateDataScene(const std::string& directory, const std::string& name);

        // データシーンへ切り替える(次フレーム先頭で切り替わる)
        void RequestChange(SceneID id, const std::string& dataScenePath);
        void RequestChangeToDataScene(const std::string& path) { RequestChange(SceneID::Data, path); }
        // 今開いているデータシーンのファイル(データシーンでなければ空)。DataScene が読み込みに使う
        const std::string& GetDataScenePath() const { return currentDataPath_; }

        // ---- ゲーム中(UI のボタンなど)からの切り替え ----
        // コードで作ったシーンの名前の一覧。シーンは全部シーンデータになったので、いつも空 (互換のため残している)
        static std::vector<std::string> GetCodeSceneNames();
        // 名前からシーンを探す。pathHint のデータシーン(ファイルがあれば) → 同じ名前のデータシーン の順。
        // 見つかれば true(データシーンなら outId = SceneID::Data、outPath = ファイル)
        static bool ResolveScene(const std::string& name, const std::string& pathHint, SceneID& outId, std::string& outPath);
        // 切り替え先にできるシーンの名前の一覧。Inspector の選択肢に使う
        // (データシーンの名前)
        static std::vector<std::string> GetSceneNames();
        // 名前でシーンを切り替える。コンポーネントの Update / イベントの途中から呼んでも安全(次フレーム先頭で処理)。
        // エディタ表示中は Scene メニューと同じ手順(Play 停止 → 未保存なら確認)を通る。
        void RequestChangeByName(const std::string& name);

        // ---- シーン遷移付きの切り替え ----
        //   transition : resources/transitions の遷移の名前(エディタの Scene Transition で作る)。空 = 遷移なし
        //   画面が隠れきった瞬間に切り替わり、新しいシーンが出てから幕が開く。
        //   遷移の途中に来た切り替えの予約は無視する(ボタンの連打などで二重に切り替わらないように)。
        //   遷移が見つからなければ、遷移なしで切り替える
        void RequestChangeByName(const std::string& name, const std::string& transition);
        // コードのシーン(SceneID)へ、遷移を付けて切り替える
        void RequestChangeWithTransition(SceneID id, const std::string& transition, const std::string& dataScenePath = std::string());

        // 今のシーンを最初からやり直す(ポーズメニューの「やり直す」など)。RequestChangeByName と同じ手順で切り替わる
        void RequestRestartFromGame(const std::string& transition = std::string());

    private:
        SceneManager() = default;
        ~SceneManager() = default;
        SceneManager(const SceneManager&) = delete;
        SceneManager& operator=(const SceneManager&) = delete;

        // ゲーム中からの切り替えを予約する(遷移があれば、画面が隠れてから予約する)
        void RequestGameChange(SceneID id, const std::string& path, const std::string& transition);
        // 実際に次のフレームで切り替える印を付ける(Play の扱い・未保存の確認が済んだあとに呼ぶ)
        void CommitChange(SceneID id, const std::string& dataScenePath);

        // 破棄するシーンの物(SceneData・カメラ)をエディタから外す(Finalize の後、破棄の前に呼ぶ)
        void ReleaseEditorReferences();

        // IDからシーンインスタンスを生成するファクトリ
        std::unique_ptr<IScene> CreateScene(SceneID id);

        std::unique_ptr<IScene> currentScene_ = nullptr;
        SceneID                 nextScene_ = SceneID::None; // None = 切り替えなし
        SceneID                 gameRequest_ = SceneID::None; // RequestChangeByName で予約されたシーン
        std::string             gameRequestPath_;             //   └ データシーンの場合のファイル
        std::string             nextDataPath_;                // nextScene_ がデータシーンの場合のファイル
        std::string             currentDataPath_;             // 今開いているデータシーンのファイル
        SceneID                 currentId_ = SceneID::None;   // 今開いているシーン
    };

} // namespace EGGEngine

//SceneManager::RequestSceneChange() で、シーン名から SceneID を探すときの優先順位は以下の通りです。