#include "AIClient.h"
#ifdef EGG_EDITOR
#include <Windows.h>
#include <winhttp.h>
#include <ShlObj.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <externals/nlohmann/json.hpp>

#pragma comment(lib, "winhttp.lib")

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace EGGEngine::AIAssist {

    namespace {

        const char* const kGeminiHost = "https://generativelanguage.googleapis.com";

        // ============================================================
        // 設定ファイル
        // ============================================================
        fs::path SettingsPath() {
            PWSTR raw = nullptr;
            fs::path folder;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &raw)) && raw) folder = raw;
            if (raw) CoTaskMemFree(raw);
            if (folder.empty()) folder = fs::current_path() / "UserSettings";
            return folder / L"EGGEngine" / L"AIAssistant.json";
        }

        std::wstring Widen(const std::string& text) {
            if (text.empty()) return std::wstring();
            const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>(n), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
            return out;
        }

        std::string TrimSlash(std::string url) {
            while (!url.empty() && (url.back() == '/' || url.back() == ' ')) url.pop_back();
            return url;
        }

        // ============================================================
        // HTTP (WinHTTP)
        // ============================================================
        struct HttpResult {
            int status = 0;             // 0 = つながらなかった
            std::string error;          // つながらなかったときの理由
            std::string body;           // 200 以外のときの中身 (エラーの説明)
        };

        struct HandleCloser {
            HINTERNET h = nullptr;
            ~HandleCloser() { if (h) WinHttpCloseHandle(h); }
        };

        // onChunk : 200 のとき、届いた分を渡す (false を返すと止める)
        HttpResult Http(Job& job, const wchar_t* method, const std::string& url, const std::vector<std::wstring>& headers,
            const std::string& body, const std::function<bool(const char*, size_t)>& onChunk) {
            HttpResult result;
            const std::wstring wurl = Widen(url);
            URL_COMPONENTS parts{};
            parts.dwStructSize = sizeof(parts);
            wchar_t host[256] = {}, path[2048] = {};
            parts.lpszHostName = host; parts.dwHostNameLength = 255;
            parts.lpszUrlPath = path; parts.dwUrlPathLength = 2047;
            wchar_t extra[2048] = {};
            parts.lpszExtraInfo = extra; parts.dwExtraInfoLength = 2047;
            if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts)) { result.error = "URL が正しくありません : " + url; return result; }
            const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;

            HandleCloser session{ WinHttpOpen(L"EGGEngine-AIAssistant/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0) };
            if (!session.h) { result.error = "通信を始められませんでした"; return result; }
            // 名前解決 10 秒・接続 10 秒・送信 60 秒・受信 10 分 (PC の AI は最初の読み込みが遅い)
            WinHttpSetTimeouts(session.h, 10000, 10000, 60000, 600000);
            HandleCloser connect{ WinHttpConnect(session.h, host, parts.nPort, 0) };
            if (!connect.h) { result.error = "接続できませんでした"; return result; }
            const std::wstring object = std::wstring(path) + extra;
            // request は Job::Cancel が閉じることもある。閉じるのは、先に ActiveHandle から取り出した方
            struct RequestHandle {
                Job& job;
                HINTERNET h = nullptr;
                ~RequestHandle() { if (job.ActiveHandle().exchange(nullptr) == h && h) WinHttpCloseHandle(h); }
            } request{ job, WinHttpOpenRequest(connect.h, method, object.c_str(), nullptr, WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0) };
            if (!request.h) { result.error = "接続できませんでした"; return result; }
            job.ActiveHandle().store(request.h);
            if (job.CancelFlag().load()) { result.error = "止めました"; return result; }

            std::wstring headerText = L"Content-Type: application/json; charset=utf-8\r\n";
            for (const std::wstring& h : headers) headerText += h + L"\r\n";
            const BOOL sent = WinHttpSendRequest(request.h, headerText.c_str(), static_cast<DWORD>(-1L),
                body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
                static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
            if (!sent || !WinHttpReceiveResponse(request.h, nullptr)) {
                if (job.CancelFlag().load()) { result.error = "止めました"; return result; }
                const DWORD code = GetLastError();
                result.error = code == ERROR_WINHTTP_CANNOT_CONNECT ? "つながりません (相手が起動していない / URL が違う)"
                    : code == ERROR_WINHTTP_TIMEOUT ? "時間切れになりました"
                    : code == ERROR_WINHTTP_NAME_NOT_RESOLVED ? "相手が見つかりません (ネットにつながっていない?)"
                    : "通信に失敗しました (エラー " + std::to_string(code) + ")";
                return result;
            }
            DWORD status = 0, size = sizeof(status);
            WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                &status, &size, WINHTTP_NO_HEADER_INDEX);
            result.status = static_cast<int>(status);

            std::vector<char> buffer(16384);
            for (;;) {
                if (job.CancelFlag().load()) break;
                DWORD read = 0;
                if (!WinHttpReadData(request.h, buffer.data(), static_cast<DWORD>(buffer.size()), &read)) {
                    if (!job.CancelFlag().load()) result.error = "受け取りの途中で切れました";
                    break;
                }
                if (read == 0) break;
                if (result.status == 200) {
                    if (onChunk && !onChunk(buffer.data(), read)) break;
                } else {
                    result.body.append(buffer.data(), read);
                }
            }
            if (job.CancelFlag().load() && result.error.empty()) result.error = "止めました";
            return result;
        }

        // 1 行ずつに分けて渡す (Ollama の NDJSON・Gemini の SSE 用)
        class LineSplitter {
        public:
            explicit LineSplitter(std::function<bool(const std::string&)> onLine) : onLine_(std::move(onLine)) {}
            bool Feed(const char* data, size_t size) {
                buffer_.append(data, size);
                size_t start = 0;
                for (size_t nl; (nl = buffer_.find('\n', start)) != std::string::npos; start = nl + 1) {
                    std::string line = buffer_.substr(start, nl - start);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    if (!line.empty() && !onLine_(line)) { buffer_.erase(0, nl + 1); return false; }
                }
                buffer_.erase(0, start);
                return true;
            }
            void Flush() { if (!buffer_.empty()) { onLine_(buffer_); buffer_.clear(); } }
        private:
            std::function<bool(const std::string&)> onLine_;
            std::string buffer_;
        };

        // エラーの中身 ({"error":{"message":..}} / {"error":".."}) から説明を取り出す
        std::string ErrorMessageOf(const std::string& body) {
            const json j = json::parse(body, nullptr, false);
            if (j.is_object() && j.contains("error")) {
                const json& e = j["error"];
                if (e.is_string()) return e.get<std::string>();
                if (e.is_object() && e.contains("message") && e["message"].is_string()) return e["message"].get<std::string>();
            }
            return body.size() > 300 ? body.substr(0, 300) + "…" : body;
        }

        std::string GeminiError(const HttpResult& r) {
            const std::string message = ErrorMessageOf(r.body);
            switch (r.status) {
            case 429:
                return "Gemini の無料枠の上限に達しました (お金はかかっていません)。\n"
                    "1 分ほど待つか、今日の分を使い切ったときは明日 (日本時間の 17 時ごろに戻ります) まで待つか、Ollama に切り替えてください。\n(" + message + ")";
            case 400:
                if (message.find("API key") != std::string::npos || message.find("API_KEY") != std::string::npos)
                    return "API キーが正しくありません。設定の API キーを確かめてください。\n(" + message + ")";
                return "Gemini に断られました : " + message;
            case 401: case 403:
                return "API キーが使えません (違うキー / 止められたキー)。\n(" + message + ")";
            case 404:
                return "そのモデルはありません。モデルの一覧を読み直して選び直してください。\n(" + message + ")";
            default:
                return "Gemini のエラー (" + std::to_string(r.status) + ") : " + message;
            }
        }

        std::string OllamaConnectionHelp(const Settings& s) {
            return "Ollama につながりません (" + s.ollamaUrl + ")。\n"
                "・Ollama を入れていなければ https://ollama.com から入れる (入れると自動で起動します)\n"
                "・入れてあるなら、スタートメニューから Ollama を起動する";
        }

        std::wstring GeminiKeyHeader(const Settings& s) { return L"x-goog-api-key: " + Widen(s.geminiKey); }

        // ============================================================
        // チャット
        // ============================================================
        void ChatOllama(Job& job, const Settings& s, const std::string& system, const std::vector<ChatMessage>& history) {
            json body;
            body["model"] = s.ollamaModel;
            body["stream"] = true;
            body["options"] = { { "num_ctx", s.ollamaContext }, { "temperature", 0.2 } };
            json messages = json::array();
            messages.push_back({ { "role", "system" }, { "content", system } });
            for (const ChatMessage& m : history) messages.push_back({ { "role", m.fromUser ? "user" : "assistant" }, { "content", m.text } });
            body["messages"] = messages;

            std::string streamError;
            LineSplitter lines([&](const std::string& line) {
                const json j = json::parse(line, nullptr, false);
                if (!j.is_object()) return true;
                if (j.contains("error")) { streamError = ErrorMessageOf(line); return false; }
                if (j.contains("message") && j["message"].contains("content") && j["message"]["content"].is_string())
                    job.AppendText(j["message"]["content"].get<std::string>());
                return true;
            });
            const HttpResult r = Http(job, L"POST", TrimSlash(s.ollamaUrl) + "/api/chat", {}, body.dump(-1, ' ', false, json::error_handler_t::replace),
                [&](const char* d, size_t n) { return lines.Feed(d, n); });
            lines.Flush();
            if (!r.error.empty()) { job.SetError(r.status == 0 && !job.CancelFlag().load() ? OllamaConnectionHelp(s) + "\n(" + r.error + ")" : r.error); return; }
            if (r.status == 404) { job.SetError("モデル「" + s.ollamaModel + "」が入っていません。「モデルを入れる」を押してください。"); return; }
            if (r.status != 200) { job.SetError("Ollama のエラー (" + std::to_string(r.status) + ") : " + ErrorMessageOf(r.body)); return; }
            if (!streamError.empty()) job.SetError("Ollama のエラー : " + streamError);
        }

        void ChatGemini(Job& job, const Settings& s, const std::string& system, const std::vector<ChatMessage>& history) {
            if (s.geminiKey.empty()) { job.SetError("Gemini の API キーが入っていません (設定を開いて入れてください)"); return; }
            json body;
            body["systemInstruction"] = { { "parts", json::array({ { { "text", system } } }) } };
            json contents = json::array();
            for (const ChatMessage& m : history) {
                contents.push_back({ { "role", m.fromUser ? "user" : "model" }, { "parts", json::array({ { { "text", m.text } } }) } });
            }
            body["contents"] = contents;
            body["generationConfig"] = { { "temperature", 0.2 } };

            std::string streamError;
            LineSplitter lines([&](const std::string& line) {
                if (line.rfind("data:", 0) != 0) return true;
                const json j = json::parse(line.substr(5), nullptr, false);
                if (!j.is_object()) return true;
                if (j.contains("error")) { streamError = ErrorMessageOf(line.substr(5)); return false; }
                if (!j.contains("candidates") || !j["candidates"].is_array() || j["candidates"].empty()) return true;
                const json& c = j["candidates"][0];
                if (c.contains("content") && c["content"].contains("parts")) {
                    for (const json& p : c["content"]["parts"]) {
                        if (p.contains("text") && p["text"].is_string() && !p.value("thought", false)) job.AppendText(p["text"].get<std::string>());
                    }
                }
                return true;
            });
            const std::string url = std::string(kGeminiHost) + "/v1beta/models/" + s.geminiModel + ":streamGenerateContent?alt=sse";
            const HttpResult r = Http(job, L"POST", url, { GeminiKeyHeader(s) }, body.dump(-1, ' ', false, json::error_handler_t::replace),
                [&](const char* d, size_t n) { return lines.Feed(d, n); });
            lines.Flush();
            if (!r.error.empty()) { job.SetError(r.error); return; }
            if (r.status != 200) { job.SetError(GeminiError(r)); return; }
            if (!streamError.empty()) job.SetError("Gemini のエラー : " + streamError);
        }

        // ============================================================
        // モデルの一覧
        // ============================================================
        void ListOllama(Job& job, const Settings& s) {
            std::string all;
            const HttpResult r = Http(job, L"GET", TrimSlash(s.ollamaUrl) + "/api/tags", {}, std::string(),
                [&](const char* d, size_t n) { all.append(d, n); return true; });
            if (!r.error.empty()) { job.SetError(r.status == 0 ? OllamaConnectionHelp(s) : r.error); return; }
            if (r.status != 200) { job.SetError("Ollama のエラー (" + std::to_string(r.status) + ")"); return; }
            const json j = json::parse(all, nullptr, false);
            std::vector<std::string> items;
            if (j.is_object() && j.contains("models")) {
                for (const json& m : j["models"]) if (m.contains("name") && m["name"].is_string()) items.push_back(m["name"].get<std::string>());
            }
            job.SetItems(std::move(items));
        }

        void ListGemini(Job& job, const Settings& s) {
            if (s.geminiKey.empty()) { job.SetError("Gemini の API キーが入っていません"); return; }
            std::string all;
            const HttpResult r = Http(job, L"GET", std::string(kGeminiHost) + "/v1beta/models?pageSize=200", { GeminiKeyHeader(s) }, std::string(),
                [&](const char* d, size_t n) { all.append(d, n); return true; });
            if (!r.error.empty()) { job.SetError(r.error); return; }
            if (r.status != 200) { job.SetError(GeminiError(r)); return; }
            const json j = json::parse(all, nullptr, false);
            std::vector<std::string> items;
            if (j.is_object() && j.contains("models")) {
                for (const json& m : j["models"]) {
                    if (!m.contains("name") || !m["name"].is_string()) continue;
                    bool chat = false;
                    if (m.contains("supportedGenerationMethods")) {
                        for (const json& g : m["supportedGenerationMethods"]) if (g == "generateContent") chat = true;
                    }
                    std::string name = m["name"].get<std::string>();
                    if (name.rfind("models/", 0) == 0) name = name.substr(7);
                    // 文章のやり取りができる gemini だけ (画像・音声・埋め込み用は除く)
                    if (!chat || name.find("gemini") == std::string::npos) continue;
                    if (name.find("image") != std::string::npos || name.find("tts") != std::string::npos ||
                        name.find("audio") != std::string::npos || name.find("embedding") != std::string::npos ||
                        name.find("live") != std::string::npos) continue;
                    items.push_back(name);
                }
            }
            job.SetItems(std::move(items));
        }

        // ============================================================
        // Ollama のモデルを入れる
        // ============================================================
        void Pull(Job& job, const Settings& s, const std::string& model) {
            json body = { { "model", model }, { "stream", true } };
            std::string streamError;
            LineSplitter lines([&](const std::string& line) {
                const json j = json::parse(line, nullptr, false);
                if (!j.is_object()) return true;
                if (j.contains("error")) { streamError = ErrorMessageOf(line); return false; }
                const std::string status = j.value("status", std::string());
                const double total = j.value("total", 0.0), completed = j.value("completed", 0.0);
                if (total > 0.0) {
                    job.SetProgress(static_cast<float>(completed / total));
                    char text[128];
                    std::snprintf(text, sizeof(text), "%s  %.1f / %.1f GB", status.c_str(), completed / 1e9, total / 1e9);
                    job.SetStatus(text);
                } else {
                    job.SetProgress(-1.0f);
                    job.SetStatus(status);
                }
                return true;
            });
            const HttpResult r = Http(job, L"POST", TrimSlash(s.ollamaUrl) + "/api/pull", {}, body.dump(),
                [&](const char* d, size_t n) { return lines.Feed(d, n); });
            lines.Flush();
            if (!r.error.empty()) { job.SetError(r.status == 0 && !job.CancelFlag().load() ? OllamaConnectionHelp(s) : r.error); return; }
            if (r.status != 200) { job.SetError("Ollama のエラー (" + std::to_string(r.status) + ") : " + ErrorMessageOf(r.body)); return; }
            if (!streamError.empty()) { job.SetError("ダウンロードできませんでした : " + streamError); return; }
            job.SetStatus("入れ終わりました");
            job.SetProgress(1.0f);
        }

    } // namespace

    // ============================================================
    // 設定
    // ============================================================
    std::string Today() {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        char text[16];
        std::strftime(text, sizeof(text), "%Y-%m-%d", &local);
        return text;
    }

    Settings LoadSettings() {
        Settings s;
        std::ifstream in(SettingsPath(), std::ios::binary);
        if (!in) return s;
        std::ostringstream text;
        text << in.rdbuf();
        const json j = json::parse(text.str(), nullptr, false);
        if (!j.is_object()) return s;
        s.provider = j.value("provider", 0) == 1 ? Provider::Gemini : Provider::Ollama;
        s.ollamaUrl = j.value("ollamaUrl", s.ollamaUrl);
        s.ollamaModel = j.value("ollamaModel", s.ollamaModel);
        s.ollamaContext = j.value("ollamaContext", s.ollamaContext);
        s.geminiKey = j.value("geminiKey", s.geminiKey);
        s.geminiModel = j.value("geminiModel", s.geminiModel);
        s.countDate = j.value("countDate", std::string());
        s.countToday = j.value("countToday", 0);
        return s;
    }

    void SaveSettings(const Settings& s) {
        json j;
        j["provider"] = static_cast<int>(s.provider);
        j["ollamaUrl"] = s.ollamaUrl;
        j["ollamaModel"] = s.ollamaModel;
        j["ollamaContext"] = s.ollamaContext;
        j["geminiKey"] = s.geminiKey;
        j["geminiModel"] = s.geminiModel;
        j["countDate"] = s.countDate;
        j["countToday"] = s.countToday;
        const fs::path path = SettingsPath();
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << j.dump(2, ' ', false, json::error_handler_t::replace);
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
        // 受け取り待ちで止まっているときは、ハンドルを閉じて起こす
        if (void* h = activeHandle_.exchange(nullptr)) WinHttpCloseHandle(static_cast<HINTERNET>(h));
    }

    std::string Job::Text() const { std::lock_guard<std::mutex> lock(mutex_); return text_; }
    std::string Job::Error() const { std::lock_guard<std::mutex> lock(mutex_); return error_; }
    std::string Job::Status() const { std::lock_guard<std::mutex> lock(mutex_); return status_; }
    std::vector<std::string> Job::Items() const { std::lock_guard<std::mutex> lock(mutex_); return items_; }
    void Job::AppendText(const std::string& text) { std::lock_guard<std::mutex> lock(mutex_); text_ += text; }
    void Job::SetError(const std::string& error) { std::lock_guard<std::mutex> lock(mutex_); error_ = error; }
    void Job::SetStatus(const std::string& status) { std::lock_guard<std::mutex> lock(mutex_); status_ = status; }
    void Job::SetItems(std::vector<std::string> items) { std::lock_guard<std::mutex> lock(mutex_); items_ = std::move(items); }

    void Job::Run(std::function<void(Job&)> work) {
        running_.store(true);
        thread_ = std::thread([this, work = std::move(work)]() {
            work(*this);
            running_.store(false);
            finished_.store(true);
        });
    }

    std::unique_ptr<Job> Job::Chat(const Settings& settings, const std::string& system, const std::vector<ChatMessage>& history) {
        auto job = std::make_unique<Job>();
        job->Run([settings, system, history](Job& j) {
            if (settings.provider == Provider::Gemini) ChatGemini(j, settings, system, history);
            else ChatOllama(j, settings, system, history);
        });
        return job;
    }

    std::unique_ptr<Job> Job::ListModels(const Settings& settings) {
        auto job = std::make_unique<Job>();
        job->Run([settings](Job& j) {
            if (settings.provider == Provider::Gemini) ListGemini(j, settings);
            else ListOllama(j, settings);
        });
        return job;
    }

    std::unique_ptr<Job> Job::PullModel(const Settings& settings, const std::string& model) {
        auto job = std::make_unique<Job>();
        job->Run([settings, model](Job& j) { Pull(j, settings, model); });
        return job;
    }

} // namespace EGGEngine::AIAssist
#endif
