#pragma once
// ============================================================
// EditorExportWindow : メニューの「File」→「エディタを配布用に書き出す...」
//   チームの人に渡す「エディタ一式」を、エンジンのソースを入れずに 1 つのフォルダ (と zip) にまとめる。
//   受け取った人は zip を展開して EGGEngine/Editor/EGGEngine.exe を起動し、ランチャーでゲームのプロジェクトを開くだけ
//   (Visual Studio もビルドも要らない)
//
//   書き出す物 (出力先/EGGEngine/)
//     Editor/EGGEngine.exe + *.dll      : Development|x64 (エディタ付き・速い) の exe。アイコンに EGGEngine のエンブレムを書き込む
//     Editor/resources/                 : エンジンの物 (Shader / engine / EditorResources / primitives) と、
//                                         新しいプロジェクトにコピーする物 (transitions / posteffects / circle.png)、
//                                         エンジンのソースに書いてあるファイル (AxisIndicator の originalAxis.obj など)
//     Editor/Assets/Scripts/Kit/        : 新しいプロジェクトにコピーする Kit のスクリプト
//     Editor/EGGEngine/Scripting/VSCode : VSCode の AngelScript の拡張機能 (エディタから入れる物)
//     Release/EGGEngine.exe + *.dll     : Release|x64 の exe (ゲームのパッケージ化で使う。Editor の隣の Release を探すので、この形)
//     はじめに.txt
//   zip : 出力先/EGGEngine_<版>.zip (中は EGGEngine/...)。GitHub の Releases などに置いて配る
//
//   ・エンジンのソースがある所 (.sln がある EGGEngineDev) でだけ使える
//   ・書き出す前に MSBuild で Development と Release をビルドできる (裏で動く。進み具合とログはウィンドウに出る)
//   ・C++ のソース (.h / .cpp)・.pdb は入れない (シェーダー・Kit のスクリプトは入る)
// ============================================================
#ifdef EGG_EDITOR

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "externals/imgui/imgui.h"
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Core/AppIcon.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Editor/FileLauncher.h"

namespace EGGEngine {

    class EditorExportWindow {
    public:
        static EditorExportWindow* GetInstance() {
            static EditorExportWindow instance;
            return &instance;
        }
        ~EditorExportWindow() { if (worker_.joinable()) worker_.join(); }

        // エンジンのソースがある所 (書き出せる所) か
        static bool Available() { return !SolutionPath().empty(); }

        void Open() {
            open_ = true;
            if (outputDir_.empty()) {
                // 既定 : <エンジン>/../generated/Distribution (generated は git に上げないフォルダ)
                std::error_code ec;
                const std::filesystem::path sln = SolutionPath();
                const std::filesystem::path base = sln.empty() ? ProjectPaths::EngineRoot() : sln.parent_path();
                outputDir_ = Utf8(std::filesystem::weakly_canonical(base / ".." / "generated" / "Distribution", ec));
            }
            if (version_.empty()) version_ = ProjectPaths::kEngineVersion;
        }

        // ImGui::EndMainMenuBar() の後で毎フレーム呼ぶ
        void Draw() {
            if (!open_) return;
            ImGui::SetNextWindowSize(ImVec2(620.0f, 560.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("エディタを配布用に書き出す", &open_)) { ImGui::End(); return; }
            const bool busy = running_.load();
            ImGui::TextWrapped("チームの人に渡すエディタ一式 (exe・DLL・エンジンのリソース・Kit) を、C++ のソースを入れずにまとめます。"
                "受け取った人は zip を展開して EGGEngine/Editor/EGGEngine.exe を起動し、ランチャーでゲームのプロジェクトを開くだけで使えます。");
            if (!Available()) {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "エンジンのソース (.sln) がある所でだけ書き出せます");
                ImGui::End();
                return;
            }
            ImGui::BeginDisabled(busy);
            ImGui::SeparatorText("出力先");
            InputString("フォルダ", outputDir_);
            ImGui::TextDisabled("→ %s/EGGEngine と %s", outputDir_.c_str(), ZipName().c_str());
            InputString("版", version_);
            ImGui::SetItemTooltip("zip の名前と、はじめに.txt に書く版 (例 : 1.0、1.1)。エンジンを直して配り直すときに上げる");
            ImGui::SeparatorText("中身");
            ImGui::Checkbox("書き出す前に Development と Release をビルドする (MSBuild)", &build_);
            ImGui::Checkbox("zip にまとめる", &zip_);
            {
                std::error_code ec;
                for (const char* config : { "Development", "Release" }) {
                    const std::filesystem::path exe = BuiltExe(config);
                    if (std::filesystem::exists(exe, ec)) {
                        const auto time = std::chrono::clock_cast<std::chrono::system_clock>(std::filesystem::last_write_time(exe, ec));
                        const std::time_t t = std::chrono::system_clock::to_time_t(time);
                        std::tm tm{};
                        localtime_s(&tm, &t);
                        char when[64];
                        std::strftime(when, sizeof(when), "%Y/%m/%d %H:%M", &tm);
                        ImGui::TextDisabled("%s : %s (%s)", config, Utf8(exe).c_str(), when);
                    } else {
                        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "%s の exe がまだありません (%s)", config, Utf8(exe).c_str());
                    }
                }
            }
            ImGui::Spacing();
            if (ImGui::Button("書き出す", ImVec2(160.0f, 0.0f))) Start();
            ImGui::EndDisabled();
            ImGui::SameLine();
            const std::filesystem::path last = LastOutput();
            ImGui::BeginDisabled(last.empty() || busy);
            if (ImGui::Button("書き出したフォルダを開く")) FileLauncher::OpenWithDefaultApp(last);
            ImGui::EndDisabled();
            const std::string status = Status();
            if (!status.empty()) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", status.c_str());

            ImGui::SeparatorText("ログ");
            ImGui::BeginChild("##editorExportLog", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (const std::string& line : log_) ImGui::TextUnformatted(line.c_str());
                if (logChanged_) { ImGui::SetScrollHereY(1.0f); logChanged_ = false; }
            }
            ImGui::EndChild();
            ImGui::End();
        }

    private:
        EditorExportWindow() = default;
        static constexpr const char* kFolderName = "EGGEngine";
        static constexpr const char* kExeName = "EGGEngine.exe";
        static constexpr const char* kMarkerFile = "EGGEngineEditor.json";     // 書き出したフォルダの印 (これがある物だけ作り直す)

        // ---------------- 文字・パス ----------------
        static std::string Utf8(const std::filesystem::path& path) {
            const std::u8string s = path.u8string();
            return std::string(s.begin(), s.end());
        }
        static std::filesystem::path FromUtf8(const std::string& s) {
            return std::filesystem::path(std::u8string(s.begin(), s.end()));
        }
        static std::string Lower(std::string s) {
            for (char& c : s) if (static_cast<unsigned char>(c) < 0x80) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }
        static std::string WideToUtf8(const std::wstring& w) {
            if (w.empty()) return std::string();
            const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<size_t>(n), '\0');
            WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
            return s;
        }
        static std::string ToUtf8Log(const std::string& a) {
            if (a.empty()) return a;
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, a.c_str(), static_cast<int>(a.size()), nullptr, 0) > 0) return a;
            const int n = MultiByteToWideChar(GetACP(), 0, a.c_str(), static_cast<int>(a.size()), nullptr, 0);
            if (n <= 0) return a;
            std::wstring w(static_cast<size_t>(n), L'\0');
            MultiByteToWideChar(GetACP(), 0, a.c_str(), static_cast<int>(a.size()), w.data(), n);
            return WideToUtf8(w);
        }
        static bool InputString(const char* label, std::string& value) {
            char buffer[512];
            const size_t n = (std::min)(value.size(), sizeof(buffer) - 1);
            std::memcpy(buffer, value.data(), n);
            buffer[n] = '\0';
            if (!ImGui::InputText(label, buffer, sizeof(buffer))) return false;
            value = buffer;
            return true;
        }

        // ---------------- 場所 ----------------
        static std::filesystem::path SolutionPath() {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(ProjectPaths::EngineRoot(), ec)) {
                if (e.is_regular_file(ec) && Lower(Utf8(e.path().extension())) == ".sln") return e.path();
            }
            return {};
        }
        // <ソリューション>/../generated/outputs/<config>/<今の exe の名前>
        static std::filesystem::path BuiltExe(const char* config) {
            wchar_t self[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, self, MAX_PATH);
            const std::filesystem::path exeName = std::filesystem::path(self).filename();
            const std::filesystem::path sln = SolutionPath();
            const std::filesystem::path dir = sln.empty() ? ProjectPaths::EngineRoot() : sln.parent_path();
            std::error_code ec;
            return std::filesystem::weakly_canonical(dir / ".." / "generated" / "outputs" / config / exeName, ec);
        }
        std::string ZipName() const { return std::string(kFolderName) + "_" + (version_.empty() ? std::string("1.0") : version_) + ".zip"; }

        // ---------------- ログ ----------------
        void Log(const std::string& line) {
            std::lock_guard<std::mutex> lock(mutex_);
            log_.push_back(line);
            if (log_.size() > 3000) log_.erase(log_.begin(), log_.begin() + 1000);
            logChanged_ = true;
        }
        void SetStatus(const std::string& status) { std::lock_guard<std::mutex> lock(mutex_); status_ = status; }
        std::string Status() { std::lock_guard<std::mutex> lock(mutex_); return status_; }
        std::filesystem::path LastOutput() { std::lock_guard<std::mutex> lock(mutex_); return lastOutput_; }

        // ---------------- 外のプログラム ----------------
        int Run(const std::wstring& commandLine, const std::filesystem::path& workingDir, std::vector<std::string>* outLines = nullptr) {
            SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
            HANDLE readPipe = nullptr, writePipe = nullptr;
            if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return -1;
            SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = writePipe;
            si.hStdError = writePipe;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
            PROCESS_INFORMATION pi{};
            std::wstring command = commandLine;
            const std::wstring dir = workingDir.wstring();
            const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                dir.empty() ? nullptr : dir.c_str(), &si, &pi);
            CloseHandle(writePipe);
            if (!ok) { CloseHandle(readPipe); return -1; }
            std::string pending;
            char buffer[4096];
            DWORD read = 0;
            auto emit = [&](std::string line) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                line = ToUtf8Log(line);
                if (outLines) outLines->push_back(line);
                else Log(line);
            };
            while (ReadFile(readPipe, buffer, static_cast<DWORD>(sizeof(buffer)), &read, nullptr) && read > 0) {
                pending.append(buffer, read);
                size_t at;
                while ((at = pending.find('\n')) != std::string::npos) {
                    emit(pending.substr(0, at));
                    pending.erase(0, at + 1);
                }
            }
            if (!pending.empty()) emit(pending);
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD code = 0;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            CloseHandle(readPipe);
            return static_cast<int>(code);
        }

        std::filesystem::path FindMSBuild() {
            wchar_t programFiles[MAX_PATH] = {};
            if (!GetEnvironmentVariableW(L"ProgramFiles(x86)", programFiles, MAX_PATH)) return {};
            const std::filesystem::path vswhere = std::filesystem::path(programFiles) / L"Microsoft Visual Studio" / L"Installer" / L"vswhere.exe";
            std::error_code ec;
            if (!std::filesystem::exists(vswhere, ec)) return {};
            std::vector<std::string> lines;
            Run(L"\"" + vswhere.wstring() + L"\" -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find MSBuild\\**\\Bin\\MSBuild.exe",
                {}, &lines);
            for (const std::string& line : lines) {
                const std::filesystem::path path = FromUtf8(line);
                if (!line.empty() && std::filesystem::exists(path, ec)) return path;
            }
            return {};
        }

        bool Build(const char* config) {
            SetStatus(std::string(config) + " をビルドしています...");
            const std::filesystem::path sln = SolutionPath();
            const std::filesystem::path msbuild = FindMSBuild();
            if (msbuild.empty()) {
                Log("[エラー] MSBuild が見つかりません。Visual Studio で Development|x64 と Release|x64 をビルドしてから、「ビルドする」を外して書き出してください");
                return false;
            }
            SetEnvironmentVariableW(L"VSLANG", L"1033");
            const std::wstring wconfig(config, config + std::strlen(config));
            const std::wstring command = L"\"" + msbuild.wstring() + L"\" \"" + sln.wstring() +
                L"\" /t:Build /p:Configuration=" + wconfig + L" /p:Platform=x64 /m /nologo /v:minimal";
            Log("---- " + std::string(config) + "|x64 をビルド ----");
            const int code = Run(command, sln.parent_path());
            if (code != 0) { Log("[エラー] " + std::string(config) + " のビルドに失敗しました (終了コード " + std::to_string(code) + ")"); return false; }
            return true;
        }

        // ---------------- コピー ----------------
        int copied_ = 0;
        bool CopyOneFile(const std::filesystem::path& from, const std::filesystem::path& to) {
            std::error_code ec;
            std::filesystem::create_directories(to.parent_path(), ec);
            std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) { Log("[エラー] コピーできませんでした : " + Utf8(from) + " (" + ec.message() + ")"); return false; }
            if (++copied_ % 50 == 0) SetStatus("コピーしています... (" + std::to_string(copied_) + " ファイル)");
            return true;
        }
        // フォルダの中身を全部 (リンクの先も辿る。.h / .cpp / .pdb は入れない)
        bool CopyFolder(const std::filesystem::path& from, const std::filesystem::path& to) {
            namespace fs = std::filesystem;
            std::error_code ec;
            if (!fs::is_directory(from, ec)) { Log("[注意] フォルダがありません (飛ばします) : " + Utf8(from)); return true; }
            for (auto it = fs::recursive_directory_iterator(from, fs::directory_options::follow_directory_symlink, ec);
                 it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                const std::string ext = Lower(Utf8(it->path().extension()));
                if (ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".pdb") continue;
                if (!CopyOneFile(it->path(), to / fs::relative(it->path(), from, ec))) return false;
            }
            return true;
        }
        // exe (名前を EGGEngine.exe に) と、その隣の DLL
        bool CopyExe(const std::filesystem::path& exe, const std::filesystem::path& toFolder) {
            namespace fs = std::filesystem;
            std::error_code ec;
            if (!fs::exists(exe, ec)) { Log("[エラー] exe がありません : " + Utf8(exe)); return false; }
            if (!CopyOneFile(exe, toFolder / kExeName)) return false;
            for (const auto& e : fs::directory_iterator(exe.parent_path(), ec)) {
                if (e.is_regular_file(ec) && Lower(Utf8(e.path().extension())) == ".dll") {
                    if (!CopyOneFile(e.path(), toFolder / e.path().filename())) return false;
                }
            }
            return true;
        }

        // エンジンのソースに書いてある "resources/..." のファイル (起動時・エディタで読む物)
        std::vector<std::string> SourceResources(const std::filesystem::path& engine) {
            namespace fs = std::filesystem;
            std::set<std::string> found;
            std::error_code ec;
            static const std::regex kLiteral(R"re("((?:resources/)?[A-Za-z0-9_\-./]+\.[A-Za-z0-9]{2,5})")re");
            for (auto it = fs::recursive_directory_iterator(engine / "EGGEngine", ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                const std::string ext = Lower(Utf8(it->path().extension()));
                if (ext != ".h" && ext != ".cpp") continue;
                std::ifstream file(it->path(), std::ios::binary);
                const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
                for (std::sregex_iterator m(text.begin(), text.end(), kLiteral), end; m != end; ++m) {
                    std::string rel = (*m)[1].str();
                    if (rel.rfind("resources/", 0) != 0) {
                        if (rel.find('/') != std::string::npos) continue;
                        rel = "resources/" + rel;       // フォルダの無い名前は resources の直下 (CreateFromOBJ などの既定)
                    }
                    const fs::path path = engine / FromUtf8(rel);
                    if (fs::is_regular_file(path, ec) && fs::file_size(path, ec) < (32ull << 20)) found.insert(rel);
                }
            }
            return std::vector<std::string>(found.begin(), found.end());
        }

        // ---------------- zip (圧縮なし。ファイル名は UTF-8) ----------------
        static uint32_t Crc32(const char* data, size_t size) {
            static uint32_t table[256];
            static bool ready = false;
            if (!ready) {
                for (uint32_t i = 0; i < 256; ++i) {
                    uint32_t c = i;
                    for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                    table[i] = c;
                }
                ready = true;
            }
            uint32_t crc = 0xFFFFFFFFu;
            for (size_t i = 0; i < size; ++i) crc = table[(crc ^ static_cast<uint8_t>(data[i])) & 0xFFu] ^ (crc >> 8);
            return ~crc;
        }
        bool WriteZip(const std::filesystem::path& zipPath, const std::filesystem::path& folder) {
            namespace fs = std::filesystem;
            std::ofstream zip(zipPath, std::ios::binary | std::ios::trunc);
            if (!zip.is_open()) { Log("[エラー] zip を作れませんでした : " + Utf8(zipPath)); return false; }
            auto put16 = [&zip](uint32_t v) { const char b[2] = { char(v & 0xFF), char((v >> 8) & 0xFF) }; zip.write(b, 2); };
            auto put32 = [&zip](uint32_t v) { const char b[4] = { char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF), char((v >> 24) & 0xFF) }; zip.write(b, 4); };
            SYSTEMTIME now{};
            GetLocalTime(&now);
            const uint32_t dosTime = (static_cast<uint32_t>(now.wHour) << 11) | (static_cast<uint32_t>(now.wMinute) << 5) | (now.wSecond / 2u);
            const uint32_t dosDate = (static_cast<uint32_t>(now.wYear - 1980) << 9) | (static_cast<uint32_t>(now.wMonth) << 5) | now.wDay;
            struct Record { std::string name; uint32_t crc, size, offset; };
            std::vector<Record> records;
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(folder, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                std::ifstream file(it->path(), std::ios::binary);
                const std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
                const uint64_t offset = static_cast<uint64_t>(zip.tellp());
                if (offset + data.size() > 0xFFFFFFFFull) { Log("[エラー] zip が大きすぎます (4GB まで)"); return false; }
                Record r;
                r.name = Utf8(folder.filename()) + "/" + Utf8(fs::relative(it->path(), folder, ec).generic_u8string());
                r.crc = Crc32(data.data(), data.size());
                r.size = static_cast<uint32_t>(data.size());
                r.offset = static_cast<uint32_t>(offset);
                put32(0x04034b50u); put16(20); put16(0x0800); put16(0); put16(dosTime); put16(dosDate);
                put32(r.crc); put32(r.size); put32(r.size); put16(static_cast<uint32_t>(r.name.size())); put16(0);
                zip.write(r.name.data(), static_cast<std::streamsize>(r.name.size()));
                zip.write(data.data(), static_cast<std::streamsize>(data.size()));
                records.push_back(std::move(r));
                if (records.size() % 50 == 0) SetStatus("zip にまとめています... (" + std::to_string(records.size()) + " ファイル)");
            }
            if (records.size() > 0xFFFF) { Log("[エラー] zip に入れるファイルが多すぎます"); return false; }
            const uint32_t centralStart = static_cast<uint32_t>(zip.tellp());
            for (const Record& r : records) {
                put32(0x02014b50u); put16(20); put16(20); put16(0x0800); put16(0); put16(dosTime); put16(dosDate);
                put32(r.crc); put32(r.size); put32(r.size); put16(static_cast<uint32_t>(r.name.size())); put16(0); put16(0);
                put16(0); put16(0); put32(0); put32(r.offset);
                zip.write(r.name.data(), static_cast<std::streamsize>(r.name.size()));
            }
            const uint32_t centralSize = static_cast<uint32_t>(zip.tellp()) - centralStart;
            put32(0x06054b50u); put16(0); put16(0);
            put16(static_cast<uint32_t>(records.size())); put16(static_cast<uint32_t>(records.size()));
            put32(centralSize); put32(centralStart); put16(0);
            zip.close();
            if (!zip) { Log("[エラー] zip を書き込めませんでした"); return false; }
            Log("zip : " + Utf8(zipPath) + " (" + std::to_string(records.size()) + " ファイル)");
            return true;
        }

        // ---------------- 書き出し ----------------
        void Start() {
            if (running_.exchange(true)) return;
            if (worker_.joinable()) worker_.join();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                log_.clear();
            }
            worker_ = std::thread([this] {
                const bool ok = Export();
                Log(ok ? "書き出しました" : "書き出せませんでした");
                SetStatus("");
                running_ = false;
            });
        }

        bool Export() {
            namespace fs = std::filesystem;
            std::error_code ec;
            copied_ = 0;
            const fs::path sln = SolutionPath();
            if (sln.empty()) { Log("[エラー] .sln が見つかりません"); return false; }
            const fs::path engine = ProjectPaths::EngineRoot();
            if (build_ && (!Build("Development") || !Build("Release"))) return false;

            // ---- 出力先 (前に書き出した物だけを消して作り直す) ----
            const fs::path base = FromUtf8(outputDir_);
            const fs::path out = base / kFolderName;
            if (fs::exists(out, ec)) {
                if (!fs::exists(out / "Editor" / kMarkerFile, ec)) {
                    Log("[エラー] " + Utf8(out) + " がもうあります (このウィンドウで書き出した物ではないので、消しません)。出力先を変えてください");
                    return false;
                }
                SetStatus("前に書き出した物を消しています...");
                fs::remove_all(out, ec);
                if (ec) { Log("[エラー] 前に書き出した物を消せませんでした (エディタを起動したままになっていませんか) : " + ec.message()); return false; }
            }
            fs::create_directories(out, ec);
            const fs::path editor = out / "Editor";
            const fs::path release = out / "Release";

            // ---- exe ----
            SetStatus("exe をコピーしています...");
            if (!CopyExe(BuiltExe("Development"), editor)) return false;
            if (!CopyExe(BuiltExe("Release"), release)) return false;
            // エディタの exe のアイコン = EGGEngine のエンブレム (エクスプローラー・タスクバーに出る)。
            //   Release の exe には書かない (ゲームのパッケージ化で、ゲームのアイコンを書き込むため)
            {
                const fs::path icon = engine / AppIcon::kEditorIconPath;
                std::string iconError;
                if (!fs::is_regular_file(icon, ec)) Log("[注意] アイコンの画像がありません : " + Utf8(icon));
                else if (!AppIcon::WriteToExe(editor / kExeName, Utf8(icon), iconError)) Log("[注意] exe にアイコンを書き込めませんでした : " + iconError);
                else Log("アイコン : EGGEngine のエンブレムを書き込みました");
            }

            // ---- リソース ----
            SetStatus("リソースをコピーしています...");
            std::vector<std::string> folders = ProjectPaths::EngineFolders();
            for (const char* extra : { "resources/transitions", "resources/posteffects", "Assets/Scripts/Kit", "EGGEngine/Scripting/VSCode" }) folders.push_back(extra);
            for (const std::string& rel : folders) {
                Log("フォルダ : " + rel);
                if (!CopyFolder(engine / FromUtf8(rel), editor / FromUtf8(rel))) return false;
            }
            std::vector<std::string> files = ProjectPaths::EngineDefaultFiles();
            for (const std::string& rel : SourceResources(engine)) files.push_back(rel);
            std::sort(files.begin(), files.end());
            files.erase(std::unique(files.begin(), files.end()), files.end());
            for (const std::string& rel : files) {
                const fs::path to = editor / FromUtf8(rel);
                if (fs::exists(to, ec)) continue;           // フォルダでもうコピーした物
                if (!fs::is_regular_file(engine / FromUtf8(rel), ec)) continue;
                Log("ファイル : " + rel);
                if (!CopyOneFile(engine / FromUtf8(rel), to)) return false;
            }

            // ---- 印・説明 ----
            {
                nlohmann::json marker;
                marker["version"] = version_;
                marker["engineVersion"] = ProjectPaths::kEngineVersion;
                std::time_t t = std::time(nullptr);
                std::tm tm{};
                localtime_s(&tm, &t);
                char when[64];
                std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &tm);
                marker["exportedAt"] = when;
                std::ofstream(editor / kMarkerFile, std::ios::binary) << marker.dump(4) << "\n";
                const std::string readme =
                    "EGGEngine エディタ (版 " + version_ + ")\r\n"
                    "\r\n"
                    "1. このフォルダ (EGGEngine) を好きな所に置く (日本語の無い場所がおすすめ)\r\n"
                    "2. Editor/EGGEngine.exe を起動する\r\n"
                    "3. ランチャーの「既存のプロジェクトを開く」で、git から取ってきたゲームのフォルダを選ぶ\r\n"
                    "   (2 回目からは、ランチャーの一覧に出る)\r\n"
                    "\r\n"
                    "・新しい版をもらったら、このフォルダごと入れ替える (ゲームのプロジェクトはそのまま)\r\n"
                    "・Release フォルダは、ゲームのパッケージ化 (File → パッケージ化) で使う。消さないこと\r\n"
                    "・使い方はエンジンのリファレンス (チームで共有しているページ) を見てください\r\n";
                std::ofstream(out / u8"はじめに.txt", std::ios::binary) << readme;
            }
            Log("コピーしたファイル : " + std::to_string(copied_));
            {
                std::lock_guard<std::mutex> lock(mutex_);
                lastOutput_ = base;
            }

            // ---- zip ----
            if (zip_) {
                SetStatus("zip にまとめています...");
                if (!WriteZip(base / FromUtf8(ZipName()), out)) return false;
            }
            return true;
        }

        bool open_ = false;
        std::string outputDir_;
        std::string version_;
        bool build_ = true;
        bool zip_ = true;
        std::atomic<bool> running_{ false };
        std::thread worker_;
        std::mutex mutex_;
        std::vector<std::string> log_;
        bool logChanged_ = false;
        std::string status_;
        std::filesystem::path lastOutput_;
    };

} // namespace EGGEngine

#endif
