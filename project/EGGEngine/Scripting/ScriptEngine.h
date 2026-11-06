#pragma once
// ============================================================
// ScriptEngine : AngelScript のスクリプトの管理役 (シングルトン)
//
//   ・起動時 : Assets/Scripts の *.as (サブフォルダも) を全部まとめてコンパイルし、
//             Component を継承したクラスを ComponentRegistry に登録する (Add Component に並ぶ)
//   ・エディタでは *.as を監視し、保存したらすぐコンパイルし直して差し替える
//     (Play 中は差し替えを待ち、Stop した後に行う。エラーがあれば前の版のまま動く)
//   ・C++ の ScriptComponent が、ここを通してスクリプトの Start / Update などを呼ぶ
//   ・スクリプトから見える API は ScriptBindings.cpp (VSCode の補完用に Assets/Scripts/as.predefined も書き出す)
//
//   AngelScript はエンジンに組み込み (externals/angelscript)。.NET などは要らない
// ============================================================
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/AI/BehaviorTreeValue.h"
#include "EGGEngine/Scripting/AIGuide.h"

class asIScriptEngine;
class asIScriptModule;
class asIScriptObject;
class asIScriptFunction;
class asITypeInfo;
class CScriptBuilder;
class asIScriptContext;

namespace EGGEngine {

    class ScriptComponent;

    struct ScriptFieldInfo {
        std::string name;
        std::string type;               // "float" "int" "bool" "string" "Vector3" "Vector2" "Color" "GameObject" "KeyCode" "enum"
        int propertyIndex = -1;         // asITypeInfo のプロパティの番号
        int typeId = 0;
        nlohmann::json defaultValue;
        std::vector<std::string> options;   // enum の値の名前
        std::vector<int> optionValues;
        std::string header;             // [Header("...")] : この項目の前に出す見出し
        std::string assetExtensions;    // [Asset(".png;.jpg")] : resources のファイルから選ぶ
        bool multiline = false;         // [Text] : 複数行の入力欄
    };

    struct ScriptTypeInfo {
        std::string name;               // クラス名 = コンポーネントの登録名
        std::string file;               // 書かれているファイル (Assets/Scripts/...)
        asITypeInfo* type = nullptr;
        asIScriptFunction* factory = nullptr;
        std::vector<ScriptFieldInfo> fields;
        // 書いてあるメソッド (無ければ nullptr)
        asIScriptFunction* start = nullptr;
        asIScriptFunction* update = nullptr;
        asIScriptFunction* lateUpdate = nullptr;
        asIScriptFunction* onDestroy = nullptr;
        asIScriptFunction* contact[4] = { nullptr, nullptr, nullptr, nullptr };   // TriggerEnter / TriggerExit / CollisionEnter / CollisionExit
        asIScriptFunction* onEvent = nullptr;
    };

    class ScriptEngine {
    public:
        static ScriptEngine* GetInstance();

        void Initialize();
        void Update();      // 毎フレーム (EGGEngine::Update から)
        void Finalize();

        // ---- 型情報 ----
        bool IsReady() const { return module_ != nullptr; }
        uint32_t Generation() const { return generation_; }      // コンパイルし直すたびに +1
        const ScriptTypeInfo* FindType(const std::string& name) const;
        bool IsScriptType(const std::string& name) const { return FindType(name) != nullptr; }
        asIScriptEngine* Engine() const { return engine_; }

        // 1 フレームに 1 回だけ Time を進める (最初に動く ScriptComponent が呼ぶ)
        void BeginFrameOnce(float dt);

        // スクリプトを呼ぶ間、「どのシーンのどのオブジェクトから呼ばれたか」を覚えておく (入れ子にしてよい)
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

        // ---- インスタンス (ScriptComponent から使う) ----
        asIScriptObject* CreateObject(const ScriptTypeInfo& type, uint32_t ownerId);
        void ApplyField(asIScriptObject* object, const ScriptFieldInfo& field, const nlohmann::json& value);
        // 呼ぶ。arg の意味は関数による (dt / 相手のオブジェクト / イベント名と送り主)
        void Call(asIScriptObject* object, asIScriptFunction* function, const char* what);
        void CallFloat(asIScriptObject* object, asIScriptFunction* function, float value, const char* what);
        void CallObject(asIScriptObject* object, asIScriptFunction* function, uint32_t objectId, const char* what);
        void CallEvent(asIScriptObject* object, asIScriptFunction* function, const std::string& name, uint32_t senderId);
        void ReleaseObject(asIScriptObject* object);

        // ---- 変数を名前で読み書きする (ビヘイビアツリーの GetField / SetField が使う) ----
        //   private の変数も読める。変数が無ければ get_<名前> のプロパティ (bool isDead { get const ... } など) を呼ぶ
        //   enum は値の名前 (文字列)、GameObject はオブジェクト、Vector2 / Color はベクトルになる
        bool ReadProperty(asIScriptObject* object, const std::string& name, AI::BTValue& out);
        bool WriteProperty(asIScriptObject* object, const std::string& name, const AI::BTValue& value);
        struct PropertyEntry {
            std::string name;
            std::string type;           // "float" "Vector3" など (スクリプトでの書き方)
            bool writable = true;       // get だけのプロパティは false
            bool isPrivate = false;
        };
        // className のクラスの読める値の一覧 (Component の基底の物は除く)
        std::vector<PropertyEntry> ListProperties(const std::string& className) const;

        // 生きている ScriptComponent (GetComponent / FindObjectsOfType と、終了時の後始末に使う)
        void AddLive(ScriptComponent* component) { live_.insert(component); }
        void RemoveLive(ScriptComponent* component) { live_.erase(component); }
        const std::set<ScriptComponent*>& Live() const { return live_; }

        // ---- コンパイル ----
        void RequestCompile();
        bool IsCompiling() const { return false; }      // コンパイルはその場で終わる
        bool HasCompileErrors() const { return !lastErrors_.empty(); }
        std::vector<std::string> CompileErrors() const { return lastErrors_; }
        std::string StatusText() const;

        // ---- スクリプトファイル ----
        static std::filesystem::path ScriptFilePath(const std::string& className);
        bool HasScriptFile(const std::string& className) const;
        // Assets/Scripts/<className>.as をひな形から作る (作ったらすぐコンパイルする)
        bool CreateScript(const std::string& className, std::string& error);
        // VSCode で開く (見つからなければ既定のアプリで開く)
        void OpenScript(const std::string& className);
        void OpenScriptsFolder();
        // file を VSCode で開く (workspace をフォルダとして開いて、file を表示する)。VSCode が無ければ既定のアプリで開く
        static void OpenFileInVSCode(const std::filesystem::path& workspace, const std::filesystem::path& file);

        // ---- ログ (Debug::Log とコンパイル結果) ----
        struct LogEntry { int level = 0; std::string text; };   // level 0:Log 1:Warning 2:Error
        void AddLog(int level, const std::string& text);
        std::vector<LogEntry> GetLogs() const;
        void ClearLogs();

        static constexpr const char* kScriptsDir = "Assets/Scripts";
        static constexpr const char* kExtension = ".as";
        static constexpr const char* kPredefinedFile = "Assets/Scripts/as.predefined";

#ifdef EGG_EDITOR
        // ---- エディタ UI ----
        static constexpr const char* kNewScriptPopupId = "New Script Component";
        void DrawMenu();                                // メインメニューの「Scripts」
        // AI アシスタント向けの説明 (AGENTS.md / CLAUDE.md / .github/copilot-instructions.md) をプロジェクトの直下に作る
        void WriteAIGuide();
        // AI に聞く用の文章 (説明 + API の全部 + 選択中のオブジェクトのスクリプト + エラー) をクリップボードへ
        void CopyAIPrompt();
        // AI に渡す材料 (AI に聞く用にコピー・AI アシスタントのウィンドウで使う)
        struct AIContext {
            std::string guide;                          // AGENTS.md と同じ中身 (AI_NOTES.md・AI_MEMORY.md も入る)
            std::string predefined;                     // API の全部 (as.predefined)
            std::string selectedObject;                 // 選択中のオブジェクトの名前 (無ければ空)
            std::vector<AIGuide::ChatFile> scripts;     // 選択中のオブジェクトのスクリプト + エラーの出ているスクリプト
            std::vector<std::string> errors;            // コンパイルエラー + Console の最近のエラー
        };
        AIContext CollectAIContext();
        void DrawInspectorStatus();                     // Inspector に出す一行 (エラー / Play 後に反映)
        // New Component のダイアログ。作られたら true (createdName にクラス名)
        bool DrawNewScriptPopup(std::string& createdName);
#endif

    private:
        ScriptEngine() = default;
        ~ScriptEngine() = default;
        ScriptEngine(const ScriptEngine&) = delete;
        ScriptEngine& operator=(const ScriptEngine&) = delete;

        bool EnsureEngine();
        void GenerateIncludes();
        static int OnInclude(const char* include, const char* from, CScriptBuilder* builder, void* userParam);
        bool Compile();
        void ApplyTypes(asIScriptModule* module, void* builder);
        uint64_t ScanSignature(bool& anyScript) const;
        bool IsEditorPlaying() const;
        void WritePredefinedFile();
        std::string BuildAIGuideText();                 // AGENTS.md などの中身
        asIScriptContext* Prepare(asIScriptObject* object, asIScriptFunction* function);
        void Execute(asIScriptContext* context, const char* what);

        asIScriptEngine* engine_ = nullptr;
        asIScriptModule* module_ = nullptr;
        bool engineFailed_ = false;
        int moduleCounter_ = 0;

        std::map<std::string, ScriptTypeInfo> types_;
        // AI 向けの説明に載せる C++ のコンポーネント (GenerateIncludes で集める) : 型名, 見出し, 動作か, 値 ("float speed" など)
        struct NativeComponentSummary { std::string type, category; bool isAction = false; std::vector<std::pair<std::string, std::string>> fields; };
        std::vector<NativeComponentSummary> nativeComponents_;
        std::map<std::string, std::string> includes_;      // #include "EGGEngine/<名前>" の中身 (名前 → スクリプト)
        std::vector<std::string> registered_;
        std::set<ScriptComponent*> live_;
        uint32_t generation_ = 0;
        int gameObjectProperty_ = 0;
        // 値の変換に使う型の id (エンジンを作った後に 1 回だけ調べる)
        struct ValueTypeIds { int string = 0, vector3 = 0, vector2 = 0, color = 0, gameObject = 0; bool ready = false; };
        mutable ValueTypeIds valueTypes_;
        const ValueTypeIds& ValueTypes() const;
        bool ToValue(int typeId, const void* address, AI::BTValue& out) const;
        bool FromValue(int typeId, void* address, const AI::BTValue& value) const;        // Component::gameObject のプロパティ番号

        uint64_t frameCounter_ = 0;
        uint64_t lastFrameNotified_ = 0;
        bool wasPlaying_ = false;

        uint64_t lastSignature_ = 0;
        double nextScanTime_ = 0.0;
        bool pendingReload_ = false;
        std::vector<std::string> lastErrors_;
        std::vector<std::string> compileMessages_;      // コンパイル中に出たメッセージ (エラー / 警告)

#ifdef EGG_EDITOR
        char newScriptName_[64] = "NewComponent";
        std::string newScriptError_;
#endif
    };

} // namespace EGGEngine
