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

} // namespace FileLauncher
} // namespace EGGEngine
