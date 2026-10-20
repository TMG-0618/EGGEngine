#pragma once
// ============================================================
// ScriptEngine : C# スクリプトの管理役(シングルトン)
//
//   ・起動時: Library/ScriptAssemblies にビルド済みの DLL があれば読み込み、
//             C# の Component 派生クラスを ComponentRegistry に登録する(Add Component に並ぶ)
//   ・エディタ(Debug)では Assets/Scripts の *.cs を監視し、変わったら裏で dotnet build → 差し替え
//     (Play 中は差し替えを待ち、Stop した後に行う)
//   ・C++ 側の ScriptComponent が、ここを通して C# の Start / Update などを呼ぶ
//
//   C# を使うには .NET SDK(8 以降)が必要。無い場合は C# コンポーネントが使えないだけで、エンジンは普通に動く。
// ============================================================
#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <externals/nlohmann/json.hpp>

#include "EGGEngine/Scripting/ScriptHost.h"
#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    struct ScriptFieldInfo {
        std::string name;
        std::string type;               // "float" "int" "bool" "string" "Vector3" "GameObject" "KeyCode" "Color"
        nlohmann::json defaultValue;
    };

    struct ScriptTypeInfo {
        std::string name;               // クラス名 = コンポーネントの登録名
        std::vector<ScriptFieldInfo> fields;
    };

    class ScriptEngine {
    public:
        static ScriptEngine* GetInstance();

        void Initialize();
        void Update();      // 毎フレーム(EGGEngine::Update から)
        void Finalize();

        // ---- 型情報 ----
        bool IsReady() const { return host_.IsReady(); }
        uint32_t Generation() const { return generation_; }      // 読み込み直すたびに +1
        const ScriptTypeInfo* FindType(const std::string& name) const;
        bool IsScriptType(const std::string& name) const { return FindType(name) != nullptr; }
        const Scripting::ManagedApi* Api() const { return host_.IsReady() ? &host_.Api() : nullptr; }

        // 1フレームに1回だけ C# の Time を進める(最初に動く ScriptComponent が呼ぶ)
        void BeginFrameOnce(float dt);

        // C# を呼ぶ間、「どのシーンのどのオブジェクトから呼ばれたか」を覚えておく(入れ子にしてよい)
        class CallScope {
        public:
            CallScope(const GameObject& owner, IEventSink* events);
            ~CallScope();
            CallScope(const CallScope&) = delete;
            CallScope& operator=(const CallScope&) = delete;
        private:
            GameObject prevOwner_;
            IEventSink* prevEvents_ = nullptr;
            bool prevValid_ = false;
        };

        // ---- コンパイル ----
        void RequestCompile();
        bool IsCompiling() const { return compiling_.load(); }
        bool HasCompileErrors() const;
        std::vector<std::string> CompileErrors() const;
        std::string StatusText() const;

        // ---- スクリプトファイル ----
        static std::filesystem::path ScriptFilePath(const std::string& className);
        bool HasScriptFile(const std::string& className) const;
        // Assets/Scripts/<className>.cs をひな形から作る(作ったらすぐコンパイルを始める)
        bool CreateScript(const std::string& className, std::string& error);
        // VSCode で開く(見つからなければ既定のアプリで開く)
        void OpenScript(const std::string& className);
        void OpenScriptsFolder();
        // file を VSCode で開く (workspace をフォルダとして開いて、file を表示する)。VSCode が無ければ既定のアプリで開く
        static void OpenFileInVSCode(const std::filesystem::path& workspace, const std::filesystem::path& file);

        // ---- ログ(Debug.Log とコンパイル結果) ----
        struct LogEntry { int level = 0; std::string text; };   // level 0:Log 1:Warning 2:Error
        void AddLog(int level, const std::string& text);
        std::vector<LogEntry> GetLogs() const;
        void ClearLogs();

#ifdef EGG_EDITOR
        // ---- エディタ UI ----
        static constexpr const char* kNewScriptPopupId = "New C# Component";
        void DrawMenu();                                // メインメニューの「Scripts」
        void DrawInspectorStatus();                     // Inspector に出す一行(コンパイル中 / エラー)
        // New Component のダイアログ。作られたら true(createdName にクラス名)
        bool DrawNewScriptPopup(std::string& createdName);
#endif

    private:
        ScriptEngine() = default;
        ~ScriptEngine() = default;
        ScriptEngine(const ScriptEngine&) = delete;
        ScriptEngine& operator=(const ScriptEngine&) = delete;

        struct BuildResult {
            bool success = false;
            std::vector<std::string> errors;
            int warningCount = 0;
        };

        bool EnsureHost();
        bool IsCoreStale() const;
        void Reload();
        void ApplyTypes(const std::string& json);
        void StartBuild();
        void FinishBuild();
        BuildResult RunBuild();
        uint64_t ScanSignature(bool& anyScript) const;
        bool IsEditorPlaying() const;

        Scripting::ScriptHost host_;
        std::filesystem::path dotnetRoot_;
        std::filesystem::file_time_type loadedCoreTime_{};
        bool hostFailed_ = false;
        bool coreChangedWarned_ = false;

        std::map<std::string, ScriptTypeInfo> types_;
        std::vector<std::string> registered_;
        uint32_t generation_ = 0;

        uint64_t frameCounter_ = 0;
        uint64_t lastFrameNotified_ = 0;

        // ビルド(別スレッド)
        std::thread buildThread_;
        std::atomic<bool> compiling_{ false };
        std::atomic<bool> buildFinished_{ false };
        BuildResult buildResult_;
        std::string targetFramework_;
        uint64_t lastBuiltSignature_ = 0;
        double nextScanTime_ = 0.0;
        bool pendingReload_ = false;
        bool compileQueued_ = false;

        mutable std::mutex mutex_;      // lastErrors_ / buildResult_
        std::vector<std::string> lastErrors_;

#ifdef EGG_EDITOR
        char newScriptName_[64] = "NewComponent";
        std::string newScriptError_;
#endif
    };

} // namespace EGGEngine
