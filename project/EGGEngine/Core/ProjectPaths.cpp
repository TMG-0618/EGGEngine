#include "ProjectPaths.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <system_error>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <ShlObj.h>

#include <externals/nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace EGGEngine::ProjectPaths {

    namespace {

        fs::path g_engineRoot;

        bool ReadAll(const fs::path& path, std::string& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return false;
            std::ostringstream ss;
            ss << in.rdbuf();
            out = ss.str();
            return true;
        }

        bool WriteAll(const fs::path& path, const std::string& text) {
            std::error_code ec;
            fs::create_directories(path.parent_path(), ec);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << text;
            return static_cast<bool>(out);
        }

        fs::path KnownFolder(REFKNOWNFOLDERID id) {
            PWSTR path = nullptr;
            fs::path result;
            if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)) && path) result = path;
            if (path) CoTaskMemFree(path);
            return result;
        }

        fs::path RecentFile() {
            fs::path appData = KnownFolder(FOLDERID_RoamingAppData);
            if (appData.empty()) appData = g_engineRoot / "UserSettings";
            return appData / L"EGGEngine" / L"Projects.json";
        }

        long long NowSeconds() {
            using namespace std::chrono;
            return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
        }

        bool SameFolder(const fs::path& a, const fs::path& b) {
            std::error_code ec;
            if (fs::exists(a, ec) && fs::exists(b, ec)) return fs::equivalent(a, b, ec);
            return fs::weakly_canonical(a, ec) == fs::weakly_canonical(b, ec);
        }

        // フォルダへのリンク (ジャンクション) を作る。管理者でなくても作れる
        bool MakeJunction(const fs::path& link, const fs::path& target) {
            std::error_code ec;
            fs::create_directories(link.parent_path(), ec);
            std::wstring command = L"cmd.exe /c mklink /J \"" + link.wstring() + L"\" \"" + target.wstring() + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            std::vector<wchar_t> buffer(command.begin(), command.end());
            buffer.push_back(L'\0');
            if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
            WaitForSingleObject(pi.hProcess, 10000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return fs::exists(link, ec);
        }

        // folder の中の、エンジンのフォルダへのリンクを用意する (エンジン自身のフォルダなら何もしない)
        bool LinkEngineFolders(const fs::path& folder, std::string& error) {
            std::error_code ec;
            if (SameFolder(folder, g_engineRoot)) return true;
            // 前の版のリンク (resources/Shader など) を外す。リンクだけ外れて、リンクの先 (エンジンの物) は消えない。
            //   本物のフォルダ (自分で置いた物) は触らない
            for (const std::string& rel : LegacyEngineLinks()) {
                const fs::path link = folder / FromUtf8(rel);
                const DWORD attributes = GetFileAttributesW(link.c_str());
                if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) RemoveDirectoryW(link.c_str());
            }
            for (const std::string& rel : EngineFolders()) {
                const fs::path target = g_engineRoot / FromUtf8(rel);
                const fs::path link = folder / FromUtf8(rel);
                if (!fs::exists(target, ec)) continue;
                const DWORD attributes = GetFileAttributesW(link.c_str());
                if (attributes != INVALID_FILE_ATTRIBUTES) {
                    if (!(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                        // 自分で置いた本物のフォルダはそのまま使う。ただし空のフォルダは外してリンクにする
                        // (プロジェクトをエクスプローラーでコピーすると、リンクが空のフォルダになることがある。
                        //  そのままだとシェーダー・プリミティブの画像が無くて起動できない)
                        if (!fs::is_empty(link, ec) || ec) continue;
                        if (!RemoveDirectoryW(link.c_str())) continue;                 // 空のフォルダしか消えない (中身は消さない)
                    } else {
                        if (fs::exists(link, ec) && fs::equivalent(link, target, ec)) continue;
                        RemoveDirectoryW(link.c_str());                                // 前の PC / 前のエンジンを指しているリンクを外す (中身は消えない)
                    }
                }
                if (!MakeJunction(link, target)) {
                    error = ToUtf8(link) + " を作れませんでした";
                    return false;
                }
            }
            for (const std::string& rel : EngineDefaultFiles()) {
                const fs::path target = folder / FromUtf8(rel);
                const fs::path source = g_engineRoot / FromUtf8(rel);
                if (fs::exists(target, ec) || !fs::exists(source, ec)) continue;
                fs::create_directories(target.parent_path(), ec);
                fs::copy_file(source, target, fs::copy_options::skip_existing, ec);
            }
            return true;
        }

    } // namespace

    std::string ToUtf8(const fs::path& path) {
        const std::u8string s = path.u8string();
        return std::string(reinterpret_cast<const char*>(s.data()), s.size());
    }

    fs::path FromUtf8(const std::string& text) {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
    }

    void CaptureEngineRoot() {
        std::error_code ec;
        if (!g_engineRoot.empty()) return;
        // ショートカットなどから起動して、作業フォルダが exe の場所でないとき : exe の隣にエンジンの物 (EngineResources/Shaders) があれば、そこへ移る
        //   (配布したエディタ = Editor/EGGEngine.exe の隣に resources がある形)
        if (!fs::exists(fs::current_path(ec) / "EngineResources" / "Shaders", ec)) {
            wchar_t self[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, self, MAX_PATH);
            const fs::path exeDir = fs::path(self).parent_path();
            if (fs::exists(exeDir / "EngineResources" / "Shaders", ec)) fs::current_path(exeDir, ec);
        }
        g_engineRoot = fs::current_path(ec);
    }

    const fs::path& EngineRoot() {
        CaptureEngineRoot();
        return g_engineRoot;
    }

    fs::path ProjectRoot() {
        std::error_code ec;
        return fs::current_path(ec);
    }

    std::string ProjectName() { return ReadProjectName(ProjectRoot()); }

    bool LooksLikeProject(const fs::path& folder) {
        std::error_code ec;
        if (!fs::is_directory(folder, ec)) return false;
        return fs::exists(folder / kProjectFile, ec) || fs::is_directory(folder / "resources", ec) || fs::is_directory(folder / "Assets", ec);
    }

    std::string ReadProjectName(const fs::path& folder) {
        std::string text;
        if (ReadAll(folder / kProjectFile, text)) {
            const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
            if (j.is_object() && j.contains("name") && j["name"].is_string() && !j["name"].get<std::string>().empty()) return j["name"].get<std::string>();
        }
        fs::path base = folder;
        if (base.filename().empty()) base = base.parent_path();
        // EGGEngineDev/project のように「project」という名前のフォルダは、その上のフォルダの名前を使う
        if (base.filename() == "project" && !base.parent_path().filename().empty()) return ToUtf8(base.parent_path().filename());
        return ToUtf8(base.filename());
    }

    bool Open(const fs::path& folder, std::string& error) {
        CaptureEngineRoot();
        std::error_code ec;
        const fs::path absolute = fs::absolute(folder, ec);
        if (!fs::is_directory(absolute, ec)) {
            error = ToUtf8(absolute) + " がありません";
            return false;
        }
        if (!LinkEngineFolders(absolute, error)) return false;
        // 印のファイル (無い古いプロジェクトには作る)
        if (!fs::exists(absolute / kProjectFile, ec)) {
            nlohmann::json j;
            j["name"] = ReadProjectName(absolute);
            j["engineVersion"] = kEngineVersion;
            WriteAll(absolute / kProjectFile, j.dump(4) + "\n");
        }
        fs::current_path(absolute, ec);
        if (ec) {
            error = ToUtf8(absolute) + " に移れませんでした";
            return false;
        }
        AddRecent(absolute);
        return true;
    }

    std::vector<RecentProject> LoadRecent() {
        std::vector<RecentProject> list;
        std::string text;
        if (!ReadAll(RecentFile(), text)) return list;
        const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        if (!j.is_array()) return list;
        for (const auto& e : j) {
            if (!e.is_object() || !e.contains("path") || !e["path"].is_string()) continue;
            RecentProject p;
            p.path = FromUtf8(e["path"].get<std::string>());
            p.name = e.value("name", std::string());
            p.lastOpened = e.value("lastOpened", 0LL);
            list.push_back(std::move(p));
        }
        std::sort(list.begin(), list.end(), [](const RecentProject& a, const RecentProject& b) { return a.lastOpened > b.lastOpened; });
        return list;
    }

    void SaveRecent(const std::vector<RecentProject>& list) {
        nlohmann::json j = nlohmann::json::array();
        for (const auto& p : list) j.push_back({ { "path", ToUtf8(p.path) }, { "name", p.name }, { "lastOpened", p.lastOpened } });
        WriteAll(RecentFile(), j.dump(4) + "\n");
    }

    void AddRecent(const fs::path& folder) {
        std::vector<RecentProject> list = LoadRecent();
        list.erase(std::remove_if(list.begin(), list.end(), [&](const RecentProject& p) { return SameFolder(p.path, folder); }), list.end());
        RecentProject p;
        p.path = folder;
        p.name = ReadProjectName(folder);
        p.lastOpened = NowSeconds();
        list.insert(list.begin(), p);
        SaveRecent(list);
    }

    void RemoveRecent(const fs::path& folder) {
        std::vector<RecentProject> list = LoadRecent();
        list.erase(std::remove_if(list.begin(), list.end(), [&](const RecentProject& p) { return p.path == folder; }), list.end());
        SaveRecent(list);
    }

    fs::path DefaultProjectsFolder() {
        fs::path documents = KnownFolder(FOLDERID_Documents);
        if (documents.empty()) documents = g_engineRoot.parent_path();
        return documents / L"EGGEngine Projects";
    }

} // namespace EGGEngine::ProjectPaths
