#include "ScriptEngine.h"
#include "EGGEngine/DebugLog/DebugLog.h"
#include "EGGEngine/Core/BootSplash.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>

#include "EGGEngine/Scripting/ScriptProject.h"
#include "EGGEngine/Scripting/ScriptComponent.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Audio/Audio.h"
#ifdef EGG_EDITOR
#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/SceneEditor.h"
#endif

namespace fs = std::filesystem;

namespace EGGEngine {

    using namespace Scripting;

    namespace {

        // ============================================================
        // C# から呼ばれている間の「呼び出し元」
        // ============================================================
        struct ScriptContext {
            GameObject owner;
            IEventSink* events = nullptr;
            bool valid = false;
        };
        ScriptContext g_context;

        GameObject ObjectOf(uint32_t id) { return g_context.owner.WithId(id); }

        int32_t CopyString(const std::string& text, char* buffer, int32_t capacity) {
            if (buffer && capacity > 0) {
                const size_t count = (std::min)(text.size(), static_cast<size_t>(capacity - 1));
                std::memcpy(buffer, text.data(), count);
                buffer[count] = '\0';
            }
            return static_cast<int32_t>(text.size());
        }

        Vector3 ToVector(const NativeVector3* v) { return v ? Vector3(v->x, v->y, v->z) : Vector3(0.0f, 0.0f, 0.0f); }
        void FromVector(const Vector3& v, NativeVector3* out) {
            if (!out) return;
            out->x = v.x;
            out->y = v.y;
            out->z = v.z;
        }

        Input* In() { return Input::GetInstance(); }
        uint8_t KeyCodeOf(int32_t code) { return static_cast<uint8_t>((std::clamp)(code, 0, 255)); }
        bool IsMouseButton(int32_t b) { return b >= 0 && b <= 4; }

        // ============================================================
        // C# から呼ばれる関数(NativeApi)
        // ============================================================
        void N_Log(int32_t level, const char* message) {
            ScriptEngine::GetInstance()->AddLog(level, message ? message : "");
        }

        int32_t N_IsValid(uint32_t id) { return g_context.valid && ObjectOf(id).IsValid() ? 1 : 0; }
        int32_t N_GetName(uint32_t id, char* buffer, int32_t capacity) {
            return g_context.valid ? CopyString(ObjectOf(id).GetName(), buffer, capacity) : CopyString(std::string(), buffer, capacity);
        }
        int32_t N_GetTag(uint32_t id, char* buffer, int32_t capacity) {
            return g_context.valid ? CopyString(ObjectOf(id).GetTag(), buffer, capacity) : CopyString(std::string(), buffer, capacity);
        }
        int32_t N_IsActive(uint32_t id) { return g_context.valid && ObjectOf(id).IsActive() ? 1 : 0; }
        int32_t N_IsActiveInHierarchy(uint32_t id) { return g_context.valid && ObjectOf(id).IsActiveInHierarchy() ? 1 : 0; }
        void N_SetActive(uint32_t id, int32_t active) {
            if (g_context.valid) ObjectOf(id).SetActive(active != 0);
        }
        uint32_t N_FindByName(const char* name) {
            return g_context.valid && name ? g_context.owner.FindWithName(name).GetId() : 0u;
        }
        uint32_t N_FindWithTag(const char* tag) {
            if (!g_context.valid || !tag) return 0u;
            const GameObject found = g_context.owner.FindWithTag(tag);
            return found.IsValid() ? found.GetId() : 0u;
        }

        void N_GetLocalPosition(uint32_t id, NativeVector3* out) { if (g_context.valid) FromVector(ObjectOf(id).GetPosition(), out); }
        void N_SetLocalPosition(uint32_t id, NativeVector3* v) { if (g_context.valid) ObjectOf(id).SetPosition(ToVector(v)); }
        void N_GetWorldPosition(uint32_t id, NativeVector3* out) { if (g_context.valid) FromVector(ObjectOf(id).GetWorldPosition(), out); }
        void N_SetWorldPosition(uint32_t id, NativeVector3* v) { if (g_context.valid) ObjectOf(id).SetWorldPosition(ToVector(v)); }
        void N_GetRotation(uint32_t id, NativeVector3* out) { if (g_context.valid) FromVector(ObjectOf(id).GetRotation(), out); }
        void N_SetRotation(uint32_t id, NativeVector3* v) { if (g_context.valid) ObjectOf(id).SetRotation(ToVector(v)); }
        void N_GetScale(uint32_t id, NativeVector3* out) { if (g_context.valid) FromVector(ObjectOf(id).GetScale(), out); }
        void N_SetScale(uint32_t id, NativeVector3* v) { if (g_context.valid) ObjectOf(id).SetScale(ToVector(v)); }

        uint32_t N_Instantiate(uint32_t sourceId, NativeVector3* worldPosition) {
            if (!g_context.valid || !g_context.events) return 0u;
            const GameObject created = g_context.events->Instantiate(sourceId, ToVector(worldPosition));
            return created.IsValid() ? created.GetId() : 0u;
        }
        void N_Destroy(uint32_t id) {
            if (g_context.valid && g_context.events) g_context.events->Destroy(id);
        }
        void N_RaiseEvent(const char* name, uint32_t senderId) {
            if (g_context.valid && g_context.events && name && *name) g_context.events->RaiseEvent(name, ObjectOf(senderId));
        }

        int32_t N_GetKey(int32_t code) { return In()->IsKeyDown(KeyCodeOf(code)) ? 1 : 0; }
        int32_t N_GetKeyDown(int32_t code) { return In()->IsKeyTriggered(KeyCodeOf(code)) ? 1 : 0; }
        int32_t N_GetKeyUp(int32_t code) { return In()->IsKeyReleased(KeyCodeOf(code)) ? 1 : 0; }
        int32_t N_GetMouseButton(int32_t b) {
            return IsMouseButton(b) && In()->IsMouseButtonDown(static_cast<Input::MouseButton>(b)) ? 1 : 0;
        }
        int32_t N_GetMouseButtonDown(int32_t b) {
            return IsMouseButton(b) && In()->IsMouseButtonTriggered(static_cast<Input::MouseButton>(b)) ? 1 : 0;
        }
        int32_t N_GetMouseButtonUp(int32_t b) {
            return IsMouseButton(b) && In()->IsMouseButtonReleased(static_cast<Input::MouseButton>(b)) ? 1 : 0;
        }
        int32_t N_IsGamePadConnected() { return In()->IsGamePadConnected() ? 1 : 0; }
        float N_GetGamePadAxis(int32_t axis) {
            switch (axis) {
            case 0: return In()->GetLeftStickX();
            case 1: return In()->GetLeftStickY();
            case 2: return In()->GetRightStickX();
            case 3: return In()->GetRightStickY();
            case 4: return In()->GetLeftTrigger();
            case 5: return In()->GetRightTrigger();
            default: return 0.0f;
            }
        }
        Input::GamePadButton PadButton(int32_t mask) { return static_cast<Input::GamePadButton>(static_cast<uint16_t>(mask & 0xFFFF)); }
        int32_t N_GetGamePadButton(int32_t mask) { return In()->IsGamePadButtonDown(PadButton(mask)) ? 1 : 0; }
        int32_t N_GetGamePadButtonDown(int32_t mask) { return In()->IsGamePadButtonTriggered(PadButton(mask)) ? 1 : 0; }
        int32_t N_GetGamePadButtonUp(int32_t mask) { return In()->IsGamePadButtonReleased(PadButton(mask)) ? 1 : 0; }

        void N_LoadScene(const char* name) {
            if (!name || !*name) return;
            // "シーン名|遷移名" なら、シーン遷移を付けて切り替える(C# の SceneManager.LoadScene(name, transition))
            const std::string text = name;
            const size_t bar = text.find('|');
            if (bar == std::string::npos) SceneManager::GetInstance()->RequestChangeByName(text);
            else SceneManager::GetInstance()->RequestChangeByName(text.substr(0, bar), text.substr(bar + 1));
        }
        void N_SetActiveCamera(int32_t index) {
            if (g_context.valid && g_context.events) g_context.events->SetActiveCamera(index);
        }

        // ---- 音 (C# の Audio クラス) ----
        std::string Str(const char* text) { return text ? std::string(text) : std::string(); }
        uint32_t N_AudioPlay(const char* clip, const char* tag, int32_t loop, float volume, float pitch, float fadeIn, int32_t flags) {
            Audio::PlayOptions options;
            options.tag = Str(tag);
            options.loop = loop != 0;
            options.volume = volume;
            options.pitch = pitch;
            options.fadeIn = fadeIn;
            options.keepOnSceneChange = (flags & 1) != 0;
            options.ignorePause = (flags & 2) != 0;
            return Audio::GetInstance()->Play(Str(clip), options);
        }
        void N_AudioStop(uint32_t handle, float fadeOut) { Audio::GetInstance()->Stop(handle, fadeOut); }
        void N_AudioStopTag(const char* tag, float fadeOut) { Audio::GetInstance()->StopTag(Str(tag), fadeOut); }
        void N_AudioSetVolume(uint32_t handle, float volume, float fade) { Audio::GetInstance()->SetVolume(handle, volume, fade); }
        void N_AudioSetTagVolume(const char* tag, float volume, float fade) { Audio::GetInstance()->SetTagVolume(Str(tag), volume, fade); }
        float N_AudioGetTagVolume(const char* tag) { return Audio::GetInstance()->GetTagVolume(Str(tag)); }
        void N_AudioSetPitch(uint32_t handle, float pitch) { Audio::GetInstance()->SetPitch(handle, pitch); }
        void N_AudioSetTagPitch(const char* tag, float pitch) { Audio::GetInstance()->SetTagPitch(Str(tag), pitch); }
        void N_AudioSetPaused(uint32_t handle, int32_t paused) { Audio::GetInstance()->SetPaused(handle, paused != 0); }
        void N_AudioSetTagPaused(const char* tag, int32_t paused) { Audio::GetInstance()->SetTagPaused(Str(tag), paused != 0); }
        int32_t N_AudioIsPlaying(uint32_t handle) { return Audio::GetInstance()->IsPlaying(handle) ? 1 : 0; }
        int32_t N_AudioIsTagPlaying(const char* tag) { return Audio::GetInstance()->IsTagPlaying(Str(tag)) ? 1 : 0; }
        int32_t N_AudioPreload(const char* clip) { return Audio::GetInstance()->Preload(Str(clip)) ? 1 : 0; }
        void N_AudioSetMasterVolume(float volume) { Audio::GetInstance()->SetMasterVolume(volume); }
        float N_AudioGetMasterVolume() { return Audio::GetInstance()->GetMasterVolume(); }
        void N_AudioSetBGMVolume(float volume) { Audio::GetInstance()->SetBGMVolume(volume); }
        float N_AudioGetBGMVolume() { return Audio::GetInstance()->GetBGMVolume(); }
        void N_AudioSetSEVolume(float volume) { Audio::GetInstance()->SetSEVolume(volume); }
        float N_AudioGetSEVolume() { return Audio::GetInstance()->GetSEVolume(); }
        int32_t N_AudioSaveVolumeSettings() { return Audio::GetInstance()->SaveVolumeSettings() ? 1 : 0; }

        // id のオブジェクトに付いている ActionComponent を label("Type" または "Type#2")で探して Execute する
        int32_t N_ExecuteAction(uint32_t id, const char* label, float value, float dt) {
            if (!g_context.valid || !g_context.events || !label || !*label) return 0;
            const std::vector<Component*>* list = g_context.events->GetComponents(id);
            if (!list) return 0;
            std::string type = label;
            int wanted = 1;
            const size_t hash = type.rfind('#');
            if (hash != std::string::npos) {
                wanted = (std::max)(1, std::atoi(type.c_str() + hash + 1));
                type.erase(hash);
            }
            int count = 0;
            for (Component* c : *list) {
                if (!c || c->typeName != type) continue;
                auto* action = dynamic_cast<ActionComponent*>(c);
                if (!action || ++count != wanted) continue;
                action->Execute(value, dt);
                return 1;
            }
            return 0;
        }

        NativeApi MakeNativeApi() {
            NativeApi api{};
            api.Log = &N_Log;
            api.IsValid = &N_IsValid;
            api.GetName = &N_GetName;
            api.GetTag = &N_GetTag;
            api.IsActive = &N_IsActive;
            api.IsActiveInHierarchy = &N_IsActiveInHierarchy;
            api.SetActive = &N_SetActive;
            api.FindByName = &N_FindByName;
            api.FindWithTag = &N_FindWithTag;
            api.GetLocalPosition = &N_GetLocalPosition;
            api.SetLocalPosition = &N_SetLocalPosition;
            api.GetWorldPosition = &N_GetWorldPosition;
            api.SetWorldPosition = &N_SetWorldPosition;
            api.GetRotation = &N_GetRotation;
            api.SetRotation = &N_SetRotation;
            api.GetScale = &N_GetScale;
            api.SetScale = &N_SetScale;
            api.Instantiate = &N_Instantiate;
            api.Destroy = &N_Destroy;
            api.RaiseEvent = &N_RaiseEvent;
            api.GetKey = &N_GetKey;
            api.GetKeyDown = &N_GetKeyDown;
            api.GetKeyUp = &N_GetKeyUp;
            api.GetMouseButton = &N_GetMouseButton;
            api.GetMouseButtonDown = &N_GetMouseButtonDown;
            api.GetMouseButtonUp = &N_GetMouseButtonUp;
            api.IsGamePadConnected = &N_IsGamePadConnected;
            api.GetGamePadAxis = &N_GetGamePadAxis;
            api.GetGamePadButton = &N_GetGamePadButton;
            api.GetGamePadButtonDown = &N_GetGamePadButtonDown;
            api.GetGamePadButtonUp = &N_GetGamePadButtonUp;
            api.LoadScene = &N_LoadScene;
            api.SetActiveCamera = &N_SetActiveCamera;
            api.ExecuteAction = &N_ExecuteAction;
            api.AudioPlay = &N_AudioPlay;
            api.AudioStop = &N_AudioStop;
            api.AudioStopTag = &N_AudioStopTag;
            api.AudioSetVolume = &N_AudioSetVolume;
            api.AudioSetTagVolume = &N_AudioSetTagVolume;
            api.AudioGetTagVolume = &N_AudioGetTagVolume;
            api.AudioSetPitch = &N_AudioSetPitch;
            api.AudioSetTagPitch = &N_AudioSetTagPitch;
            api.AudioSetPaused = &N_AudioSetPaused;
            api.AudioSetTagPaused = &N_AudioSetTagPaused;
            api.AudioIsPlaying = &N_AudioIsPlaying;
            api.AudioIsTagPlaying = &N_AudioIsTagPlaying;
            api.AudioPreload = &N_AudioPreload;
            api.AudioSetMasterVolume = &N_AudioSetMasterVolume;
            api.AudioGetMasterVolume = &N_AudioGetMasterVolume;
            api.AudioSetBGMVolume = &N_AudioSetBGMVolume;
            api.AudioGetBGMVolume = &N_AudioGetBGMVolume;
            api.AudioSetSEVolume = &N_AudioSetSEVolume;
            api.AudioGetSEVolume = &N_AudioGetSEVolume;
            api.AudioSaveVolumeSettings = &N_AudioSaveVolumeSettings;
            return api;
        }

        // ============================================================
        // 文字列・パス
        // ============================================================
        std::string ToUtf8(const fs::path& p) {
            const std::u8string s = p.u8string();
            return std::string(reinterpret_cast<const char*>(s.data()), s.size());
        }

        std::wstring Widen(const std::string& utf8) {
            if (utf8.empty()) return std::wstring();
            const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>((std::max)(length, 0)), L'\0');
            if (length > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), length);
            return out;
        }

        std::wstring Quote(const std::wstring& s) { return L"\"" + s + L"\""; }

        double NowSeconds() {
            using namespace std::chrono;
            return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
        }

        // ============================================================
        // 子プロセス(dotnet)を実行して、出力と終了コードを受け取る
        // ============================================================
        bool RunProcess(const fs::path& exe, const std::wstring& arguments, const fs::path& workDir,
            std::string& output, DWORD& exitCode) {
            output.clear();
            exitCode = static_cast<DWORD>(-1);

            SECURITY_ATTRIBUTES sa{};
            sa.nLength = sizeof(sa);
            sa.bInheritHandle = TRUE;
            HANDLE readPipe = nullptr;
            HANDLE writePipe = nullptr;
            if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return false;
            SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
            HANDLE nullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = nullInput;
            si.hStdOutput = writePipe;
            si.hStdError = writePipe;
            PROCESS_INFORMATION pi{};

            std::wstring commandLine = Quote(exe.wstring()) + L" " + arguments;
            std::vector<wchar_t> buffer(commandLine.begin(), commandLine.end());
            buffer.push_back(L'\0');
            const std::wstring dir = workDir.wstring();
            const BOOL created = CreateProcessW(exe.wstring().c_str(), buffer.data(), nullptr, nullptr, TRUE,
                CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi);
            CloseHandle(writePipe);
            if (nullInput && nullInput != INVALID_HANDLE_VALUE) CloseHandle(nullInput);
            if (!created) {
                CloseHandle(readPipe);
                return false;
            }

            char chunk[4096];
            DWORD read = 0;
            while (ReadFile(readPipe, chunk, sizeof(chunk), &read, nullptr) && read > 0) {
                output.append(chunk, read);
            }
            CloseHandle(readPipe);
            WaitForSingleObject(pi.hProcess, INFINITE);
            GetExitCodeProcess(pi.hProcess, &exitCode);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }

        // 終了を待たずに起動する。exitCodeOut != nullptr なら終了まで待ってコードを返す
        bool Launch(const std::wstring& commandLine, DWORD* exitCodeOut) {
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            std::vector<wchar_t> buffer(commandLine.begin(), commandLine.end());
            buffer.push_back(L'\0');
            if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                return false;
            }
            if (exitCodeOut) {
                *exitCodeOut = static_cast<DWORD>(-1);
                if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, exitCodeOut);
            }
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }

        std::string ReadEnv(const char* name) {
            char* value = nullptr;
            size_t length = 0;
            if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) return std::string();
            std::string result(value);
            free(value);
            return result;
        }

        // VSCode の実行ファイル(よくある場所)。無ければ空
        fs::path FindVSCode() {
            std::error_code ec;
            std::vector<fs::path> candidates;
            const std::string local = ReadEnv("LOCALAPPDATA");
            if (!local.empty()) candidates.push_back(fs::path(local) / "Programs" / "Microsoft VS Code" / "Code.exe");
            const std::string programFiles = ReadEnv("ProgramFiles");
            if (!programFiles.empty()) candidates.push_back(fs::path(programFiles) / "Microsoft VS Code" / "Code.exe");
            for (const auto& c : candidates) {
                if (fs::exists(c, ec)) return c;
            }
            return fs::path();
        }

        // folder をワークスペースとして VSCode で開き、file があればそのファイルを表示する
        void OpenInVSCode(const fs::path& folder, const fs::path& file) {
            std::error_code ec;
            const fs::path absFolder = fs::absolute(folder, ec);
            const fs::path absFile = file.empty() ? fs::path() : fs::absolute(file, ec);
            std::thread([absFolder, absFile]() {
                std::wstring args = Quote(absFolder.wstring());
                if (!absFile.empty()) args += L" -g " + Quote(absFile.wstring());

                const fs::path code = FindVSCode();
                if (!code.empty() && Launch(Quote(code.wstring()) + L" " + args, nullptr)) return;

                // PATH に code があればそれを使う(code.cmd なので cmd 経由で呼ぶ)
                DWORD exitCode = static_cast<DWORD>(-1);
                if (Launch(L"cmd.exe /c code " + args, &exitCode) && exitCode == 0) return;

                // VSCode が無ければ、既定のアプリで開く
                const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                const std::wstring target = absFile.empty() ? absFolder.wstring() : absFile.wstring();
                ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                if (SUCCEEDED(hr)) CoUninitialize();
            }).detach();
        }

        // ビルドログからエラー行を取り出す(同じ行は1回だけ)
        void ParseBuildLog(const fs::path& log, std::vector<std::string>& errors, int& warnings) {
            errors.clear();
            warnings = 0;
            std::ifstream in(log, std::ios::binary);
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF && static_cast<unsigned char>(line[1]) == 0xBB &&
                    static_cast<unsigned char>(line[2]) == 0xBF) {
                    line.erase(0, 3);
                }
                if (line.find(": error ") != std::string::npos) {
                    // 末尾の " [....csproj]" は長いので消す
                    const size_t bracket = line.rfind(" [");
                    if (bracket != std::string::npos && line.back() == ']') line.erase(bracket);
                    const size_t start = line.find_first_not_of(' ');
                    if (start != std::string::npos) line.erase(0, start);
                    if (std::find(errors.begin(), errors.end(), line) == errors.end()) errors.push_back(line);
                } else if (line.find(": warning ") != std::string::npos) {
                    ++warnings;
                }
            }
        }

    } // namespace

    // ============================================================
    // CallScope
    // ============================================================
    ScriptEngine::CallScope::CallScope(const GameObject& owner, IEventSink* events)
        : prevOwner_(g_context.owner), prevEvents_(g_context.events), prevValid_(g_context.valid) {
        g_context.owner = owner;
        g_context.events = events;
        g_context.valid = true;
    }

    ScriptEngine::CallScope::~CallScope() {
        g_context.owner = prevOwner_;
        g_context.events = prevEvents_;
        g_context.valid = prevValid_;
    }

    // ============================================================
    // 基本
    // ============================================================
    ScriptEngine* ScriptEngine::GetInstance() {
        static ScriptEngine instance;
        return &instance;
    }

    void ScriptEngine::Initialize() {
        // dotnet の初回メッセージ・テレメトリを止める(子プロセスに引き継がれる)
        SetEnvironmentVariableW(L"DOTNET_CLI_TELEMETRY_OPTOUT", L"1");
        SetEnvironmentVariableW(L"DOTNET_NOLOGO", L"1");
        SetEnvironmentVariableW(L"DOTNET_SKIP_FIRST_TIME_EXPERIENCE", L"1");

        dotnetRoot_ = ScriptHost::FindDotnetRoot();

        std::error_code ec;
        const fs::path gameDll = fs::path(Project::kOutputDir) / (std::string(Project::kGameAssemblyName) + ".dll");

#ifdef EGG_EDITOR
        bool anyScript = false;
        ScanSignature(anyScript);
        bool builtNow = false;
        if (anyScript && dotnetRoot_.empty()) {
            AddLog(2, "[Script] .NET が見つかりません。C# コンポーネントを使うには .NET SDK (8 以降) をインストールしてください");
        } else if (anyScript && IsCoreStale()) {
            // エンジン側の C# API(ScriptCore)が古いまま読み込むと、C++ と食い違って起動できないので、
            // 先にその場でコンパイルしてから読み込む(エンジンを更新した直後の1回だけ数秒かかる)
            AddLog(0, "[Script] エンジン側の C# API が更新されたので、コンパイルしてから読み込みます...");
            BootSplash::Tick("dotnet build (EGGEngine.ScriptCore)");
            lastBuiltSignature_ = ScanSignature(anyScript);
            const BuildResult result = RunBuild();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                lastErrors_ = result.errors;
            }
            if (!result.success) {
                AddLog(2, "[Script] コンパイルエラー " + std::to_string(result.errors.size()) + " 件");
                for (const auto& e : result.errors) AddLog(2, e);
            }
            builtNow = true;
        }
#endif

        // ビルド済みの DLL があれば、すぐ読み込む(シーンより先に型を登録しておくため)
        if (fs::exists(gameDll, ec)) Reload();

#ifdef EGG_EDITOR
        // 前回の起動から .cs が変わっているかもしれないので、裏でコンパイルしておく(変わっていなければすぐ終わる)
        if (anyScript && !dotnetRoot_.empty() && !builtNow) {
            StartBuild();
            // 起動画面が出ている間は、コンパイルが終わるのを待ってから進む (最新のスクリプトで最初のシーンを始める)。
            // 長くかかりすぎるときは (2 分)、待たずに進む (終わったら今まで通り読み直す)
            if (BootSplash::IsActive()) {
                BootSplash::Tick("dotnet build (Assets/Scripts)");
                const double start = NowSeconds();
                while (compiling_.load() && !buildFinished_.load() && NowSeconds() - start < 120.0) Sleep(30);
                if (buildFinished_.load()) FinishBuild();
            }
        }
#endif
    }

    // EGGEngine/Scripting/Managed の .cs が、ビルド済みの ScriptCore.dll より新しいか(または DLL が無いか)
    bool ScriptEngine::IsCoreStale() const {
        std::error_code ec;
        const fs::path dll = fs::path(Project::kOutputDir) / (std::string(Project::kCoreAssemblyName) + ".dll");
        if (!fs::exists(dll, ec)) return true;
        const auto dllTime = fs::last_write_time(dll, ec);
        if (ec) return true;
        for (fs::directory_iterator it(Project::kCoreDir, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->path().extension() != ".cs") continue;
            if (fs::last_write_time(it->path(), ec) > dllTime) return true;
        }
        return false;
    }

    void ScriptEngine::Update() {
        ++frameCounter_;
#ifdef EGG_EDITOR
        if (buildFinished_.load()) FinishBuild();

        // 変更の監視は 1 秒に 1 回
        const double now = NowSeconds();
        if (now >= nextScanTime_) {
            nextScanTime_ = now + 1.0;
            bool anyScript = false;
            const uint64_t signature = ScanSignature(anyScript);
            if (anyScript && !dotnetRoot_.empty() && signature != lastBuiltSignature_ && !compiling_.load()) StartBuild();
        }
        if (compileQueued_ && !compiling_.load()) {
            compileQueued_ = false;
            StartBuild();
        }
        if (pendingReload_ && !IsEditorPlaying()) {
            pendingReload_ = false;
            Reload();
        }
#endif
    }

    void ScriptEngine::Finalize() {
        if (buildThread_.joinable()) buildThread_.join();
        if (host_.IsReady()) host_.Api().UnloadGameAssembly();
        types_.clear();
    }

    const ScriptTypeInfo* ScriptEngine::FindType(const std::string& name) const {
        auto it = types_.find(name);
        return it == types_.end() ? nullptr : &it->second;
    }

    void ScriptEngine::BeginFrameOnce(float dt) {
        if (lastFrameNotified_ == frameCounter_ || !host_.IsReady()) return;
        lastFrameNotified_ = frameCounter_;
        host_.Api().BeginFrame(dt);
    }

    bool ScriptEngine::IsEditorPlaying() const {
#ifdef EGG_EDITOR
        return SceneEditor::GetInstance()->IsPlaying();
#else
        return false;
#endif
    }

    // ============================================================
    // ランタイム / 読み込み
    // ============================================================
    bool ScriptEngine::EnsureHost() {
        if (host_.IsReady()) return true;
        if (hostFailed_) return false;
        if (dotnetRoot_.empty()) {
            hostFailed_ = true;
            AddLog(2, "[Script] .NET ランタイムが見つかりません。C# コンポーネントは使えません");
            return false;
        }

        // 実行中に使う ScriptCore はコピーしてから読む(元のファイルをビルドで上書きできるように)
        std::error_code ec;
        const fs::path output = Project::kOutputDir;
        const fs::path runtime = Project::kRuntimeDir;
        fs::create_directories(runtime, ec);
        const std::string core = Project::kCoreAssemblyName;
        for (const char* ext : { ".dll", ".pdb", ".runtimeconfig.json", ".deps.json" }) {
            const fs::path src = output / (core + ext);
            if (!fs::exists(src, ec)) continue;
            fs::copy_file(src, runtime / (core + ext), fs::copy_options::overwrite_existing, ec);
        }
        loadedCoreTime_ = fs::last_write_time(output / (core + ".dll"), ec);

        std::string error;
        if (!host_.Initialize(dotnetRoot_, fs::absolute(runtime / (core + ".dll"), ec),
            fs::absolute(runtime / (core + ".runtimeconfig.json"), ec), MakeNativeApi(), error)) {
            hostFailed_ = true;
            AddLog(2, "[Script] " + error);
            return false;
        }
        return true;
    }

    void ScriptEngine::Reload() {
        std::error_code ec;
        const fs::path gameDll = fs::path(Project::kOutputDir) / (std::string(Project::kGameAssemblyName) + ".dll");
        if (!fs::exists(gameDll, ec)) return;
        if (!EnsureHost()) return;

        // エンジン側の C# API(ScriptCore)は実行中に差し替えられないので、変わっていたら再起動を促す
        const auto coreTime = fs::last_write_time(fs::path(Project::kOutputDir) / (std::string(Project::kCoreAssemblyName) + ".dll"), ec);
        if (!ec && coreTime != loadedCoreTime_ && !coreChangedWarned_) {
            coreChangedWarned_ = true;
            AddLog(1, "[Script] エンジン側の C# API (EGGEngine/Scripting/Managed) が更新されました。反映するにはエディタを再起動してください");
        }

        const ManagedApi& api = host_.Api();
        const std::string path = ToUtf8(fs::absolute(gameDll, ec));
        if (api.LoadGameAssembly(path.c_str()) != 0) {
            AddLog(2, "[Script] GameScripts.dll を読み込めませんでした");
            ApplyTypes("[]");
            return;
        }
        const int32_t length = api.GetTypesJson(nullptr, 0);
        std::string json(static_cast<size_t>((std::max)(length, 0)) + 1, '\0');
        if (length > 0) api.GetTypesJson(json.data(), length + 1);
        json.resize(static_cast<size_t>((std::max)(length, 0)));
        ApplyTypes(json);
    }

    void ScriptEngine::ApplyTypes(const std::string& json) {
        ComponentRegistry& registry = ComponentRegistry::Get();
        for (const auto& name : registered_) registry.Unregister(name);
        registered_.clear();
        types_.clear();

        nlohmann::json parsed = nlohmann::json::parse(json, nullptr, false);
        if (parsed.is_array()) {
            for (const auto& t : parsed) {
                ScriptTypeInfo info;
                info.name = t.value("name", std::string());
                if (info.name.empty()) continue;
                if (t.contains("fields") && t["fields"].is_array()) {
                    for (const auto& f : t["fields"]) {
                        ScriptFieldInfo field;
                        field.name = f.value("name", std::string());
                        field.type = f.value("type", std::string());
                        field.defaultValue = f.contains("default") ? f["default"] : nlohmann::json();
                        if (!field.name.empty()) info.fields.push_back(std::move(field));
                    }
                }
                types_[info.name] = std::move(info);
            }
        }

        for (const auto& [name, info] : types_) {
            if (registry.IsRegistered(name)) {
                AddLog(1, "[Script] " + name + " は C++ のコンポーネントと同じ名前なので使えません。クラス名を変えてください");
                continue;
            }
            const std::string typeName = name;
            registry.RegisterFactory(typeName, [typeName]() -> std::unique_ptr<Component> {
                return std::make_unique<ScriptComponent>(typeName);
            });
            registered_.push_back(typeName);
        }
        ++generation_;
        AddLog(0, "[Script] C# コンポーネントを読み込みました (" + std::to_string(registered_.size()) + " 個)");
    }

    // ============================================================
    // コンパイル
    // ============================================================
    void ScriptEngine::RequestCompile() {
        if (dotnetRoot_.empty()) {
            AddLog(2, "[Script] .NET SDK が見つからないのでコンパイルできません");
            return;
        }
        if (compiling_.load()) {
            compileQueued_ = true;   // 今のビルドが終わったら、もう一度
            return;
        }
        StartBuild();
    }

    void ScriptEngine::StartBuild() {
        if (compiling_.load() || dotnetRoot_.empty()) return;
        if (buildThread_.joinable()) buildThread_.join();
        bool anyScript = false;
        lastBuiltSignature_ = ScanSignature(anyScript);
        compiling_ = true;
        buildFinished_ = false;
        buildThread_ = std::thread([this]() {
            BuildResult result = RunBuild();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                buildResult_ = std::move(result);
            }
            buildFinished_ = true;
        });
    }

    ScriptEngine::BuildResult ScriptEngine::RunBuild() {
        BuildResult result;
        std::error_code ec;
        const fs::path dotnet = ScriptHost::DotnetExecutable(dotnetRoot_);
        const fs::path workDir = fs::current_path(ec);

        // SDK の版から TargetFramework を決める(初回だけ)
        if (targetFramework_.empty()) {
            std::string output;
            DWORD exitCode = 0;
            if (!RunProcess(dotnet, L"--version", workDir, output, exitCode) || exitCode != 0) {
                result.errors.push_back(".NET SDK が見つかりません(dotnet --version が失敗)。.NET SDK 8 以降をインストールしてください");
                return result;
            }
            targetFramework_ = Project::TargetFrameworkFromSdkVersion(output);
        }

        Project::WriteIfChanged(Project::kCoreCsproj, Project::CoreCsproj(targetFramework_));
        Project::WriteIfChanged(Project::kGameCsproj, Project::GameCsproj(targetFramework_));
        fs::create_directories(Project::kOutputDir, ec);

        const std::wstring args =
            Quote(Widen(Project::kGameCsproj)) +
            L" -c Debug -nologo -v q -nodeReuse:false -fl \"-flp:LogFile=" + Widen(Project::kBuildLog) +
            L";Encoding=UTF-8;Verbosity=minimal;NoSummary\"";
        std::string output;
        DWORD exitCode = 0;
        if (!RunProcess(dotnet, L"build " + args, workDir, output, exitCode)) {
            result.errors.push_back("dotnet を起動できませんでした: " + dotnet.string());
            return result;
        }
        ParseBuildLog(Project::kBuildLog, result.errors, result.warningCount);
        result.success = (exitCode == 0);
        if (!result.success && result.errors.empty()) {
            // ログに出ない失敗(SDK が無い等)は標準出力の末尾を見せる
            std::string tail = output.size() > 600 ? output.substr(output.size() - 600) : output;
            result.errors.push_back("ビルドに失敗しました: " + tail);
        }
        return result;
    }

    void ScriptEngine::FinishBuild() {
        if (buildThread_.joinable()) buildThread_.join();
        buildFinished_ = false;
        BuildResult result;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            result = buildResult_;
            lastErrors_ = result.errors;
        }
        compiling_ = false;

        if (!result.success) {
            AddLog(2, "[Script] コンパイルエラー " + std::to_string(result.errors.size()) + " 件");
            for (const auto& e : result.errors) AddLog(2, e);
            return;
        }
        if (result.warningCount > 0) AddLog(1, "[Script] コンパイル完了(警告 " + std::to_string(result.warningCount) + " 件)");

        if (IsEditorPlaying()) {
            pendingReload_ = true;   // Play を止めたら差し替える
            AddLog(0, "[Script] コンパイル完了。Play を止めると反映されます");
        } else {
            Reload();
        }
    }

    bool ScriptEngine::HasCompileErrors() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return !lastErrors_.empty() && !compiling_.load();
    }

    std::vector<std::string> ScriptEngine::CompileErrors() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return lastErrors_;
    }

    std::string ScriptEngine::StatusText() const {
        if (dotnetRoot_.empty()) return ".NET が見つかりません";
        if (compiling_.load()) return "コンパイル中...";
        if (HasCompileErrors()) return "コンパイルエラーあり";
        if (hostFailed_) return ".NET ランタイムの起動に失敗";
        if (!host_.IsReady()) return "C# スクリプトなし";
        return "C# コンポーネント " + std::to_string(registered_.size()) + " 個";
    }

    // Assets/Scripts と ScriptCore の .cs の「変化を検出するための値」(個数・サイズ・更新時刻から作る)
    uint64_t ScriptEngine::ScanSignature(bool& anyScript) const {
        anyScript = false;
        uint64_t hash = 1469598103934665603ull;
        auto mix = [&hash](uint64_t v) {
            hash ^= v;
            hash *= 1099511628211ull;
        };
        auto scan = [&](const fs::path& dir, bool isUser) {
            std::error_code ec;
            for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                const std::string name = it->path().filename().string();
                if (it->is_directory(ec)) {
                    if (name == "obj" || name == "bin") it.disable_recursion_pending();
                    continue;
                }
                if (!it->is_regular_file(ec) || it->path().extension() != ".cs") continue;
                if (isUser) anyScript = true;
                mix(std::hash<std::string>{}(it->path().generic_string()));
                mix(static_cast<uint64_t>(it->file_size(ec)));
                mix(static_cast<uint64_t>(it->last_write_time(ec).time_since_epoch().count()));
            }
        };
        scan(Project::kScriptsDir, true);
        scan(Project::kCoreDir, false);
        return hash;
    }

    // ============================================================
    // ファイル
    // ============================================================
    fs::path ScriptEngine::ScriptFilePath(const std::string& className) {
        return fs::path(Project::kScriptsDir) / (className + ".cs");
    }

    bool ScriptEngine::HasScriptFile(const std::string& className) const {
        if (className.empty()) return false;
        std::error_code ec;
        if (fs::exists(ScriptFilePath(className), ec)) return true;
        return IsScriptType(className);
    }

    bool ScriptEngine::CreateScript(const std::string& className, std::string& error) {
        if (!Project::IsValidClassName(className)) {
            error = "名前は英字か _ で始め、英数字と _ だけにしてください(予約語・エンジンのクラス名は使えません)";
            return false;
        }
        if (ComponentRegistry::Get().IsRegistered(className)) {
            error = "同じ名前のコンポーネントが既にあります: " + className;
            return false;
        }
        std::error_code ec;
        const fs::path path = ScriptFilePath(className);
        if (fs::exists(path, ec)) {
            error = "ファイルが既にあります: " + path.generic_string();
            return false;
        }
        fs::create_directories(path.parent_path(), ec);
        if (!Project::WriteIfChanged(path, Project::NewComponentSource(className))) {
            error = "ファイルを作れませんでした: " + path.generic_string();
            return false;
        }
        AddLog(0, "[Script] 作成: " + path.generic_string());
        RequestCompile();
        return true;
    }

    void ScriptEngine::OpenScript(const std::string& className) {
        std::error_code ec;
        const fs::path path = ScriptFilePath(className);
        if (!fs::exists(path, ec)) {
            AddLog(1, "[Script] " + path.generic_string() + " が見つかりません(別のファイル名で書かれている可能性があります)");
            OpenScriptsFolder();
            return;
        }
        // csproj が無いと VSCode の補完が効かないので、先に用意しておく
        if (!fs::exists(Project::kGameCsproj, ec)) RequestCompile();
        OpenInVSCode(Project::kScriptsDir, path);
    }

    void ScriptEngine::OpenFileInVSCode(const fs::path& workspace, const fs::path& file) {
        OpenInVSCode(workspace, file);
    }

    void ScriptEngine::OpenScriptsFolder() {
        std::error_code ec;
        fs::create_directories(Project::kScriptsDir, ec);
        OpenInVSCode(Project::kScriptsDir, fs::path());
    }

    // ============================================================
    // ログ
    // ============================================================
    // ログの実体はエンジン共通の DebugLog が持つ (C++ のログと同じ Console に並べるため)
    void ScriptEngine::AddLog(int level, const std::string& text) {
        std::printf("%s\n", text.c_str());
        DebugLog::Write(static_cast<LogLevel>((std::clamp)(level, 0, 2)), text);
    }

    std::vector<ScriptEngine::LogEntry> ScriptEngine::GetLogs() const {
        std::vector<LogEntry> result;
        for (const auto& e : DebugLog::GetEntries()) result.push_back({ static_cast<int>(e.level), e.text });
        return result;
    }

    void ScriptEngine::ClearLogs() {
        DebugLog::Clear();
    }

#ifdef EGG_EDITOR
    // ============================================================
    // エディタ UI
    // ============================================================
    void ScriptEngine::DrawMenu() {
        if (!ImGui::BeginMenu("Scripts")) return;
        if (ImGui::MenuItem("Recompile", nullptr, false, !compiling_.load())) RequestCompile();
        if (ImGui::MenuItem("Open Scripts Folder (VSCode)")) OpenScriptsFolder();
        ImGui::Separator();
        ImGui::TextDisabled("%s", StatusText().c_str());
        ImGui::EndMenu();
    }

    void ScriptEngine::DrawInspectorStatus() {
        if (compiling_.load()) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "C# をコンパイル中...");
        } else if (HasCompileErrors()) {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "C# のコンパイルエラーがあります (Console を参照)");
        } else if (pendingReload_) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Play を止めると C# の変更が反映されます");
        }
    }

    bool ScriptEngine::DrawNewScriptPopup(std::string& createdName) {
        bool created = false;
        if (ImGui::BeginPopupModal(kNewScriptPopupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (ImGui::IsWindowAppearing()) {
                newScriptError_.clear();
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::TextUnformatted("C# コンポーネントを作成します (Assets/Scripts/<名前>.cs)");
            const bool enter = ImGui::InputText("Name", newScriptName_, sizeof(newScriptName_), ImGuiInputTextFlags_EnterReturnsTrue);
            if (dotnetRoot_.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), ".NET SDK が見つかりません。作成はできますが、コンパイルできません");
            }
            if (!newScriptError_.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", newScriptError_.c_str());
            }
            if (ImGui::Button("Create and Edit") || enter) {
                const std::string name = newScriptName_;
                if (CreateScript(name, newScriptError_)) {
                    createdName = name;
                    created = true;
                    OpenScript(name);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return created;
    }
#endif

} // namespace EGGEngine
