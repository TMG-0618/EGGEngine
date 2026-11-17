#include "AIAgent.h"
#ifdef EGG_EDITOR
#include <Windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Editor/EditorPreferences.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace EGGEngine::AIAgent {

    namespace {

        constexpr const char* kSettingsFile = "AIAssistant.json";

        std::wstring Widen(const std::string& text) {
            if (text.empty()) return std::wstring();
            const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>(length), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length);
            return out;
        }

        std::string Narrow(const std::wstring& text) {
            if (text.empty()) return std::string();
            const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
            std::string out(static_cast<size_t>(length), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
            return out;
        }

        std::wstring Lower(std::wstring s) {
            for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
            return s;
        }

        bool IsFile(const std::wstring& path) {
            std::error_code ec;
            return !path.empty() && fs::is_regular_file(fs::path(path), ec);
        }

        std::wstring Env(const wchar_t* name) {
            wchar_t buffer[32768];
            const DWORD length = GetEnvironmentVariableW(name, buffer, static_cast<DWORD>(std::size(buffer)));
            return (length > 0 && length < std::size(buffer)) ? std::wstring(buffer, length) : std::wstring();
        }

        // Windows のコマンドラインの決まりで 1 つの引数を囲む (" と \ の扱い)
        std::wstring QuoteArg(const std::wstring& arg) {
            if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
            std::wstring out = L"\"";
            for (size_t i = 0;; ++i) {
                size_t backslashes = 0;
                while (i < arg.size() && arg[i] == L'\\') { ++i; ++backslashes; }
                if (i == arg.size()) { out.append(backslashes * 2, L'\\'); break; }
                if (arg[i] == L'"') { out.append(backslashes * 2 + 1, L'\\'); out.push_back(L'"'); }
                else { out.append(backslashes, L'\\'); out.push_back(arg[i]); }
            }
            out.push_back(L'"');
            return out;
        }

        // exe ならそのまま、.cmd / .bat なら cmd.exe を通して起動するコマンドライン
        std::wstring BuildCommandLine(const std::wstring& program, const std::vector<std::wstring>& args) {
            std::wstring line = QuoteArg(program);
            for (const std::wstring& a : args) line += L" " + QuoteArg(a);
            const std::wstring ext = Lower(fs::path(program).extension().wstring());
            if (ext == L".cmd" || ext == L".bat") {
                // /s : 外側の " を 1 組だけ外す。中の引数はそのまま
                std::wstring comspec = Env(L"ComSpec");
                if (comspec.empty()) comspec = L"cmd.exe";
                return QuoteArg(comspec) + L" /d /s /c \"" + line + L"\"";
            }
            return line;
        }

        // カスタムの引数 (1 行) を、空白で分ける ("…" で囲んだ所は 1 つ)
        std::vector<std::wstring> SplitArgs(const std::wstring& text) {
            std::vector<std::wstring> out;
            std::wstring current;
            bool quoted = false, any = false;
            for (wchar_t c : text) {
                if (c == L'"') { quoted = !quoted; any = true; continue; }
                if (!quoted && (c == L' ' || c == L'\t')) {
                    if (any || !current.empty()) out.push_back(current);
                    current.clear();
                    any = false;
                    continue;
                }
                current.push_back(c);
            }
            if (any || !current.empty()) out.push_back(current);
            return out;
        }

        // 子プロセスの環境 : 今の環境から、API キー (従量課金になる物) だけ抜く
        std::wstring ChildEnvironment() {
            std::wstring block;
            LPWCH strings = GetEnvironmentStringsW();
            if (!strings) return block;
            for (const wchar_t* p = strings; *p; p += wcslen(p) + 1) {
                const std::wstring entry(p);
                const std::wstring name = Lower(entry.substr(0, entry.find(L'=')));
                if (name == L"anthropic_api_key" || name == L"anthropic_auth_token") continue;
                block += entry;
                block.push_back(L'\0');
            }
            FreeEnvironmentStringsW(strings);
            block.push_back(L'\0');
            return block;
        }

        std::string Trim(const std::string& s) {
            const size_t a = s.find_first_not_of(" \t\r\n");
            if (a == std::string::npos) return std::string();
            const size_t b = s.find_last_not_of(" \t\r\n");
            return s.substr(a, b - a + 1);
        }

        // ツールの名前と入力から、「今していること」の文を作る
        std::string DescribeTool(const std::string& name, const json& input) {
            auto field = [&](const char* key) -> std::string {
                const auto it = input.find(key);
                return (it != input.end() && it->is_string()) ? it->get<std::string>() : std::string();
            };
            std::string target = field("file_path");
            if (target.empty()) target = field("pattern");
            if (target.empty()) target = field("path");
            const size_t slash = target.find_last_of("/\\");
            if (slash != std::string::npos && name != "Grep" && name != "Glob") target = target.substr(slash + 1);
            if (name == "Read") return target + " を読んでいます";
            if (name == "Grep" || name == "Glob") return "探しています : " + target;
            if (name == "Edit" || name == "Write" || name == "MultiEdit") return target + " を書き換えています";
            return name + " を使っています";
        }

    } // namespace

    // ============================================================
    // 設定
    // ============================================================
    Settings LoadSettings() {
        Settings s;
        std::ifstream in(EditorPreferences::Path(kSettingsFile));
        if (!in) return s;
        const json j = json::parse(in, nullptr, false);
        if (!j.is_object()) return s;
        auto str = [&](const char* key, std::string& out) { if (j.contains(key) && j[key].is_string()) out = j[key].get<std::string>(); };
        std::string tool;
        str("tool", tool);
        s.tool = tool == "Custom" ? Tool::Custom : Tool::ClaudeCode;
        str("claudePath", s.claudePath);
        str("claudeModel", s.claudeModel);
        str("claudeEffort", s.claudeEffort);
        if (j.contains("allowEdits") && j["allowEdits"].is_boolean()) s.allowEdits = j["allowEdits"].get<bool>();
        str("customPath", s.customPath);
        str("customArgs", s.customArgs);
        str("customModel", s.customModel);
        return s;
    }

    void SaveSettings(const Settings& s) {
        EditorPreferences::EnsureDirectory();
        json j;
        j["_note"] = "このPCだけの AI アシスタントの設定です (git には上げません)。エディタの AI Assistant ウィンドウで変えられます";
        j["tool"] = s.tool == Tool::Custom ? "Custom" : "ClaudeCode";
        j["claudePath"] = s.claudePath;
        j["claudeModel"] = s.claudeModel;
        j["claudeEffort"] = s.claudeEffort;
        j["allowEdits"] = s.allowEdits;
        j["customPath"] = s.customPath;
        j["customArgs"] = s.customArgs;
        j["customModel"] = s.customModel;
        std::ofstream out(EditorPreferences::Path(kSettingsFile), std::ios::binary | std::ios::trunc);
        if (out) out << j.dump(4);
    }

    std::wstring FindClaude(const std::string& configured) {
        if (!Trim(configured).empty()) {
            const std::wstring path = Widen(Trim(configured));
            return IsFile(path) ? path : std::wstring();
        }
        wchar_t found[MAX_PATH * 2];
        for (const wchar_t* ext : { L".exe", L".cmd" }) {
            if (SearchPathW(nullptr, L"claude", ext, static_cast<DWORD>(std::size(found)), found, nullptr) > 0) return found;
        }
        const std::wstring profile = Env(L"USERPROFILE"), appData = Env(L"APPDATA");
        const std::wstring candidates[] = {
            profile.empty() ? std::wstring() : profile + L"\\.local\\bin\\claude.exe",     // ネイティブ版のインストーラーの場所
            appData.empty() ? std::wstring() : appData + L"\\npm\\claude.cmd",             // npm で入れた場合
        };
        for (const std::wstring& c : candidates) if (IsFile(c)) return c;
        return std::wstring();
    }

    // ============================================================
    // Job
    // ============================================================
    Job::~Job() {
        Cancel();
        if (thread_.joinable()) thread_.join();
    }

    void Job::Cancel() {
        cancel_.store(true);
        if (void* job = process_.load()) TerminateJobObject(static_cast<HANDLE>(job), 1);
    }

    std::string Job::Text() const { std::lock_guard<std::mutex> lock(mutex_); return text_; }
    std::string Job::Error() const { std::lock_guard<std::mutex> lock(mutex_); return error_; }
    std::string Job::Activity() const { std::lock_guard<std::mutex> lock(mutex_); return activity_; }
    std::string Job::SessionId() const { std::lock_guard<std::mutex> lock(mutex_); return sessionId_; }
    std::string Job::Model() const { std::lock_guard<std::mutex> lock(mutex_); return model_; }
    void Job::Append(const std::string& text) { std::lock_guard<std::mutex> lock(mutex_); text_ += text; }
    void Job::SetError(const std::string& error) { std::lock_guard<std::mutex> lock(mutex_); error_ = error; }
    void Job::SetActivity(const std::string& activity) { std::lock_guard<std::mutex> lock(mutex_); activity_ = activity; }

    std::unique_ptr<Job> Job::Start(const Request& request) {
        std::unique_ptr<Job> job(new Job());
        job->running_.store(true);
        const Settings& s = request.settings;

        if (s.tool == Tool::ClaudeCode) {
            const std::wstring claude = FindClaude(s.claudePath);
            if (claude.empty()) {
                job->SetError(Trim(s.claudePath).empty()
                    ? "Claude Code (claude) が見つかりませんでした。Claude Code を入れて一度ターミナルで claude を起動してログインするか、設定で claude.exe の場所を指定してください。"
                    : "設定の場所に Claude Code がありません : " + s.claudePath);
                job->running_.store(false);
                job->finished_.store(true);
                return job;
            }
            // 答え方の決まりは、システムプロンプトに足す (ファイルで渡す。Library は各自の PC だけの物)
            std::error_code ec;
            const fs::path folder = ProjectPaths::ProjectRoot() / "Library" / "AIAssistant";
            fs::create_directories(folder, ec);
            const fs::path systemFile = folder / "system.md";
            {
                std::ofstream out(systemFile, std::ios::binary | std::ios::trunc);
                out << request.systemAppend;
            }
            std::vector<std::wstring> args = {
                L"-p", L"標準入力の内容に答えてください。",
                L"--output-format", L"stream-json", L"--verbose", L"--include-partial-messages",
                L"--append-system-prompt-file", systemFile.wstring(),
                // 使える道具 : 読む・探すだけ (書き換えはエディタの「適用」で)。設定でオンにしたときだけ書き換えも
                L"--tools", s.allowEdits ? L"Read,Grep,Glob,Edit,Write" : L"Read,Grep,Glob",
                L"--permission-mode", s.allowEdits ? L"acceptEdits" : L"dontAsk",
            };
            if (!Trim(s.claudeModel).empty()) { args.push_back(L"--model"); args.push_back(Widen(Trim(s.claudeModel))); }
            if (!Trim(s.claudeEffort).empty()) { args.push_back(L"--effort"); args.push_back(Widen(Trim(s.claudeEffort))); }
            if (!request.resumeSession.empty()) { args.push_back(L"--resume"); args.push_back(Widen(request.resumeSession)); }
            {
                std::lock_guard<std::mutex> lock(job->mutex_);
                job->model_ = Trim(s.claudeModel).empty() ? "Claude Code" : "Claude Code (" + Trim(s.claudeModel) + ")";
                job->activity_ = "Claude Code を起動しています";
            }
            job->thread_ = std::thread(&Job::Run, job.get(), BuildCommandLine(claude, args), request.prompt, true, false);
            return job;
        }

        // ---- カスタム ----
        const std::wstring program = Widen(Trim(s.customPath));
        if (!IsFile(program)) {
            job->SetError(program.empty() ? "設定で、使う AI ツールの exe の場所を指定してください。" : "設定の場所にファイルがありません : " + s.customPath);
            job->running_.store(false);
            job->finished_.store(true);
            return job;
        }
        std::string argsText = s.customArgs;
        for (size_t p; (p = argsText.find("{model}")) != std::string::npos;) argsText.replace(p, 7, Trim(s.customModel));
        {
            std::lock_guard<std::mutex> lock(job->mutex_);
            job->model_ = Narrow(fs::path(program).stem().wstring()) + (Trim(s.customModel).empty() ? "" : " (" + Trim(s.customModel) + ")");
            job->activity_ = "起動しています";
        }
        job->thread_ = std::thread(&Job::Run, job.get(), BuildCommandLine(program, SplitArgs(Widen(argsText))), request.prompt, false, true);
        return job;
    }

    std::unique_ptr<Job> Job::CheckVersion(const Settings& settings) {
        std::unique_ptr<Job> job(new Job());
        job->running_.store(true);
        const std::wstring claude = FindClaude(settings.claudePath);
        if (claude.empty()) {
            job->SetError("Claude Code (claude) が見つかりませんでした");
            job->running_.store(false);
            job->finished_.store(true);
            return job;
        }
        {
            std::lock_guard<std::mutex> lock(job->mutex_);
            job->model_ = Narrow(claude);
        }
        job->thread_ = std::thread(&Job::Run, job.get(), BuildCommandLine(claude, { L"--version" }), std::string(), false, true);
        return job;
    }

    // ============================================================
    // プロセスを動かす (別スレッド)
    // ============================================================
    void Job::Run(std::wstring commandLine, std::string input, bool streamJson, bool rawText) {
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr, errRead = nullptr, errWrite = nullptr;
        auto closeHandle = [](HANDLE& h) { if (h) { CloseHandle(h); h = nullptr; } };
        auto finish = [&](const std::string& error) {
            if (!error.empty()) SetError(error);
            closeHandle(inRead); closeHandle(inWrite); closeHandle(outRead); closeHandle(outWrite); closeHandle(errRead); closeHandle(errWrite);
            SetActivity(std::string());
            running_.store(false);
            finished_.store(true);
        };
        if (!CreatePipe(&inRead, &inWrite, &sa, 0) || !CreatePipe(&outRead, &outWrite, &sa, 0) || !CreatePipe(&errRead, &errWrite, &sa, 0)) {
            finish("パイプを作れませんでした");
            return;
        }
        // 親の側のハンドルは子に渡さない
        SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = inRead;
        si.hStdOutput = outWrite;
        si.hStdError = errWrite;
        PROCESS_INFORMATION pi{};
        std::wstring environment = ChildEnvironment();
        const std::wstring workingDir = ProjectPaths::ProjectRoot().wstring();
        std::vector<wchar_t> mutableLine(commandLine.begin(), commandLine.end());
        mutableLine.push_back(L'\0');
        const BOOL created = CreateProcessW(nullptr, mutableLine.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
            environment.empty() ? nullptr : environment.data(), workingDir.empty() ? nullptr : workingDir.c_str(), &si, &pi);
        if (!created) {
            finish("AI ツールを起動できませんでした (エラー " + std::to_string(GetLastError()) + ")");
            return;
        }
        // 子・孫のプロセスをまとめて止められるように、Job オブジェクトに入れる (エディタを閉じたときも一緒に終わる)
        HANDLE jobObject = CreateJobObjectW(nullptr, nullptr);
        if (jobObject) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(jobObject, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
            AssignProcessToJobObject(jobObject, pi.hProcess);
            process_.store(jobObject);
        }
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        // 子に渡した側は閉じる (子が終わったら読み取りが終わるように)
        closeHandle(inRead); closeHandle(outWrite); closeHandle(errWrite);
        if (cancel_.load() && jobObject) TerminateJobObject(jobObject, 1);

        // 標準入力に質問を書く (別スレッド。大きくても止まらないように) / 標準エラーを読む (別スレッド)
        HANDLE writeHandle = inWrite;
        inWrite = nullptr;
        std::thread writer([writeHandle, input]() {
            size_t offset = 0;
            while (offset < input.size()) {
                DWORD written = 0;
                const DWORD chunk = static_cast<DWORD>((std::min)(input.size() - offset, size_t(64 * 1024)));
                if (!WriteFile(writeHandle, input.data() + offset, chunk, &written, nullptr) || written == 0) break;
                offset += written;
            }
            CloseHandle(writeHandle);
        });
        HANDLE errHandle = errRead;
        errRead = nullptr;
        std::thread errReader([this, errHandle]() {
            char buffer[4096];
            DWORD read = 0;
            while (ReadFile(errHandle, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                stderr_.append(buffer, read);
                if (stderr_.size() > 64 * 1024) stderr_.erase(0, stderr_.size() - 64 * 1024);
            }
            CloseHandle(errHandle);
        });

        // 標準出力を読む
        std::string pending, plain;
        char buffer[8192];
        DWORD read = 0;
        while (ReadFile(outRead, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
            if (rawText) { Append(std::string(buffer, read)); continue; }
            pending.append(buffer, read);
            for (size_t newline; (newline = pending.find('\n')) != std::string::npos;) {
                std::string line = pending.substr(0, newline);
                pending.erase(0, newline + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) continue;
                if (streamJson && line.front() == '{') HandleJsonLine(line);
                else plain += line + "\n";      // JSON でない行 (ログインしていないときのメッセージなど)
            }
        }
        if (!pending.empty()) { if (streamJson && pending.front() == '{') HandleJsonLine(pending); else plain += pending; }

        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        writer.join();
        errReader.join();
        process_.store(nullptr);
        if (jobObject) CloseHandle(jobObject);

        std::string error;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            error = error_;
            if (cancel_.load()) error = "止めました";
            else if (error.empty() && (exitCode != 0 || (text_.empty() && streamJson))) {
                std::string detail = Trim(plain.empty() ? stderr_ : plain);
                if (detail.size() > 1500) detail = "…" + detail.substr(detail.size() - 1500);
                if (exitCode != 0) error = "AI ツールがエラーで終わりました (終了コード " + std::to_string(exitCode) + ")";
                else error = "答えが返ってきませんでした";
                if (!detail.empty()) error += "\n" + detail;
                if (detail.find("login") != std::string::npos || detail.find("Login") != std::string::npos)
                    error += "\n→ ターミナルで claude を起動して /login でログインしてください";
            }
        }
        finish(error);
    }

    // Claude Code の stream-json の 1 行
    void Job::HandleJsonLine(const std::string& line) {
        const json j = json::parse(line, nullptr, false);
        if (!j.is_object()) return;
        const std::string type = j.value("type", std::string());
        if (type == "system") {
            const std::string subtype = j.value("subtype", std::string());
            if (subtype == "init") {
                std::lock_guard<std::mutex> lock(mutex_);
                if (j.contains("session_id") && j["session_id"].is_string()) sessionId_ = j["session_id"].get<std::string>();
                if (j.contains("model") && j["model"].is_string()) model_ = "Claude Code (" + j["model"].get<std::string>() + ")";
                activity_ = "考えています";
            } else if (subtype == "api_retry") {
                SetActivity("通信をやり直しています (" + std::to_string(j.value("attempt", 0)) + " 回目)");
            }
            return;
        }
        if (type == "stream_event" && j.contains("event") && j["event"].is_object()) {
            const json& e = j["event"];
            const std::string eventType = e.value("type", std::string());
            if (eventType == "message_start") {
                // 道具を使った後の続きの答え : 前の文との間を空ける
                std::lock_guard<std::mutex> lock(mutex_);
                if (!text_.empty() && text_.back() != '\n') text_ += "\n\n";
            } else if (eventType == "content_block_delta" && e.contains("delta") && e["delta"].is_object()) {
                const json& d = e["delta"];
                if (d.value("type", std::string()) == "text_delta" && d.contains("text") && d["text"].is_string()) {
                    sawDelta_ = true;
                    Append(d["text"].get<std::string>());
                    SetActivity("書いています");
                }
            }
            return;
        }
        if (type == "assistant" && j.contains("message") && j["message"].is_object()) {
            const json& content = j["message"].value("content", json::array());
            if (!content.is_array()) return;
            for (const json& c : content) {
                const std::string kind = c.value("type", std::string());
                if (kind == "tool_use") {
                    const std::string name = c.value("name", std::string());
                    SetActivity(DescribeTool(name, c.value("input", json::object())));
                    if (name == "Edit" || name == "Write" || name == "MultiEdit") editedFiles_.store(true);
                } else if (kind == "text" && !sawDelta_ && c.contains("text") && c["text"].is_string()) {
                    // 少しずつ届く文が無い版の Claude Code : まとめて届いた文を足す
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (!text_.empty() && text_.back() != '\n') text_ += "\n\n";
                    text_ += c["text"].get<std::string>();
                }
            }
            return;
        }
        if (type == "result") {
            std::lock_guard<std::mutex> lock(mutex_);
            if (j.contains("session_id") && j["session_id"].is_string()) sessionId_ = j["session_id"].get<std::string>();
            const bool isError = j.value("is_error", false);
            const std::string result = (j.contains("result") && j["result"].is_string()) ? j["result"].get<std::string>() : std::string();
            if (isError) {
                error_ = result.empty() ? "Claude Code がエラーを返しました (" + j.value("subtype", std::string()) + ")" : result;
            } else if (text_.empty() && !result.empty()) {
                text_ = result;
            }
        }
    }

} // namespace EGGEngine::AIAgent
#endif
