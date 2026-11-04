#include "EGGEngine/Editor/FileLauncher.h"

#include <algorithm>
#include <cctype>
#include <system_error>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>

#include "EGGEngine/Scripting/ScriptEngine.h"

namespace fs = std::filesystem;

namespace EGGEngine {
namespace FileLauncher {

    namespace {
        std::string LowerExtension(const fs::path& file) {
            std::string e = file.extension().string();
            std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return e;
        }

        bool HasExtension(const fs::path& file, std::initializer_list<const char*> list) {
            const std::string e = LowerExtension(file);
            for (const char* x : list) if (e == x) return true;
            return false;
        }

        fs::path Absolute(const fs::path& file) {
            std::error_code ec;
            const fs::path a = fs::absolute(file, ec);
            return ec ? file : a.lexically_normal();
        }

        // ShellExecute は COM を使うことがあるので、別スレッドで COM を用意して呼ぶ (エディタを止めない)
        void ShellOpenAsync(std::wstring target, std::wstring parameters, std::wstring fallback) {
            std::thread([target = std::move(target), parameters = std::move(parameters), fallback = std::move(fallback)]() {
                const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                const HINSTANCE result = ShellExecuteW(nullptr, L"open", target.c_str(),
                    parameters.empty() ? nullptr : parameters.c_str(), nullptr, SW_SHOWNORMAL);
                if (reinterpret_cast<INT_PTR>(result) <= 32 && !fallback.empty()) {
                    ShellExecuteW(nullptr, L"open", fallback.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                if (SUCCEEDED(hr)) CoUninitialize();
            }).detach();
        }
    }

    bool IsTextFile(const fs::path& file) {
        return HasExtension(file, { ".json", ".as", ".predefined", ".cs", ".cpp", ".h", ".hpp", ".c", ".hlsl", ".hlsli", ".txt", ".md", ".ini",
                                    ".mtl", ".gltf", ".csproj", ".xml", ".yaml", ".yml" });
    }

    bool IsPhotoFile(const fs::path& file) {
        return HasExtension(file, { ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tif", ".tiff", ".webp" });
    }

    void Open(const fs::path& file) {
        if (IsTextFile(file)) OpenInVSCode(file);
        else if (IsPhotoFile(file)) OpenInPhotos(file);
        else OpenWithDefaultApp(file);
    }

    void OpenInVSCode(const fs::path& file) {
        // スクリプト (*.as) は Scripts フォルダをワークスペースにする (as.predefined があるので補完が効く)
        const std::string generic = file.lexically_normal().generic_string();
        const fs::path workspace = generic.rfind("Assets/Scripts/", 0) == 0 ? fs::path("Assets/Scripts") : fs::path(".");
        ScriptEngine::OpenFileInVSCode(workspace, file);
    }

    void OpenInPhotos(const fs::path& file) {
        const std::wstring path = Absolute(file).wstring();
        // フォトの URI。フォトが無い (使えない) ときは、既定のアプリで開く
        ShellOpenAsync(L"ms-photos:viewer?fileName=" + path, L"", path);
    }

    void OpenWithDefaultApp(const fs::path& file) {
        ShellOpenAsync(Absolute(file).wstring(), L"", L"");
    }

    void ShowInExplorer(const fs::path& file) {
        ShellOpenAsync(L"explorer.exe", L"/select,\"" + Absolute(file).wstring() + L"\"", L"");
    }

    bool MoveToRecycleBin(const fs::path& file, std::string& error) {
        std::error_code ec;
        if (!fs::exists(file, ec)) { error = "ファイルがありません"; return false; }
        // SHFileOperation のパスは「\0\0」で終わる (複数のファイルを並べられる形)
        std::wstring from = Absolute(file).wstring();
        from.push_back(L'\0');
        from.push_back(L'\0');
        SHFILEOPSTRUCTW op{};
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
        const int result = SHFileOperationW(&op);
        if (result != 0 || op.fAnyOperationsAborted) {
            error = "ごみ箱へ移せませんでした (コード " + std::to_string(result) + ")";
            return false;
        }
        return true;
    }

    bool OpenFolderInVisualStudio(const fs::path& folder, std::string& error) {
        // Visual Studio の場所は vswhere (Visual Studio Installer に入っている) で調べる
        wchar_t programFiles[MAX_PATH] = {};
        if (!GetEnvironmentVariableW(L"ProgramFiles(x86)", programFiles, MAX_PATH)) { error = "Program Files が見つかりません"; return false; }
        const fs::path vswhere = fs::path(programFiles) / L"Microsoft Visual Studio" / L"Installer" / L"vswhere.exe";
        std::error_code ec;
        if (!fs::exists(vswhere, ec)) { error = "Visual Studio が入っていないようです (vswhere.exe がありません)"; return false; }
        std::wstring command = L"\"" + vswhere.wstring() + L"\" -latest -prerelease -products * -property productPath";
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE readPipe = nullptr, writePipe = nullptr;
        if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) { error = "vswhere を動かせませんでした"; return false; }
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = writePipe;
        si.hStdError = writePipe;
        PROCESS_INFORMATION pi{};
        const BOOL started = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        CloseHandle(writePipe);
        std::string output;
        if (started) {
            char buffer[1024];
            DWORD read = 0;
            while (ReadFile(readPipe, buffer, sizeof(buffer), &read, nullptr) && read > 0) output.append(buffer, read);
            WaitForSingleObject(pi.hProcess, 5000);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
        CloseHandle(readPipe);
        // 1 行目が devenv.exe の場所 (Windows の文字コード)
        const size_t end = output.find_first_of("\r\n");
        const std::string line = output.substr(0, end);
        if (line.empty()) { error = "Visual Studio が見つかりません"; return false; }
        const int n = MultiByteToWideChar(CP_ACP, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0);
        std::wstring devenv(static_cast<size_t>((std::max)(n, 0)), L'\0');
        MultiByteToWideChar(CP_ACP, 0, line.c_str(), static_cast<int>(line.size()), devenv.data(), n);
        if (!fs::exists(devenv, ec)) { error = "Visual Studio が見つかりません"; return false; }
        const std::wstring args = L"\"" + Absolute(folder).wstring() + L"\"";
        const HINSTANCE result = ShellExecuteW(nullptr, L"open", devenv.c_str(), args.c_str(), Absolute(folder).wstring().c_str(), SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) { error = "Visual Studio を起動できませんでした"; return false; }
        return true;
    }

} // namespace FileLauncher
} // namespace EGGEngine
