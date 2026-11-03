#include "ScriptHost.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

namespace EGGEngine::Scripting {

    namespace {

#ifdef _WIN32
        using char_t = wchar_t;
#define EGG_HOST_CALLTYPE __cdecl
#define EGG_DELEGATE_CALLTYPE __stdcall
        constexpr const char* kHostFxrName = "hostfxr.dll";
        constexpr const char* kDotnetExe = "dotnet.exe";
#else
        using char_t = char;
#define EGG_HOST_CALLTYPE
#define EGG_DELEGATE_CALLTYPE
        constexpr const char* kHostFxrName = "libhostfxr.so";
        constexpr const char* kDotnetExe = "dotnet";
#endif

        // ---- hostfxr.h / coreclr_delegates.h と同じ宣言(SDK のヘッダを使わずに済むよう自前で書く) ----
        using hostfxr_handle = void*;
        using hostfxr_initialize_for_runtime_config_fn = int32_t(EGG_HOST_CALLTYPE*)(const char_t* runtimeConfigPath, const void* parameters, hostfxr_handle* hostContext);
        using hostfxr_get_runtime_delegate_fn = int32_t(EGG_HOST_CALLTYPE*)(const hostfxr_handle hostContext, int32_t type, void** delegate);
        using hostfxr_close_fn = int32_t(EGG_HOST_CALLTYPE*)(const hostfxr_handle hostContext);
        using load_assembly_and_get_function_pointer_fn = int32_t(EGG_DELEGATE_CALLTYPE*)(
            const char_t* assemblyPath, const char_t* typeName, const char_t* methodName,
            const char_t* delegateTypeName, void* reserved, void** delegate);
        constexpr int32_t kHdtLoadAssemblyAndGetFunctionPointer = 5;   // hostfxr_delegate_type
        const char_t* const kUnmanagedCallersOnlyMethod = reinterpret_cast<const char_t*>(static_cast<intptr_t>(-1));

        // Bridge.Initialize の型
        using bridge_initialize_fn = int32_t(EGG_DELEGATE_CALLTYPE*)(NativeApi* native, ManagedApi* managed);

        std::basic_string<char_t> ToHostString(const std::filesystem::path& p) {
#ifdef _WIN32
            return p.wstring();
#else
            return p.string();
#endif
        }

        std::basic_string<char_t> ToHostString(const char* text) {
#ifdef _WIN32
            std::wstring out;
            for (const char* c = text; *c; ++c) out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*c)));
            return out;
#else
            return std::string(text);
#endif
        }

        void* LoadLibraryAt(const std::filesystem::path& path) {
#ifdef _WIN32
            return static_cast<void*>(::LoadLibraryW(path.wstring().c_str()));
#else
            return dlopen(path.string().c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
        }

        void* GetExport(void* library, const char* name) {
#ifdef _WIN32
            return reinterpret_cast<void*>(::GetProcAddress(static_cast<HMODULE>(library), name));
#else
            return dlsym(library, name);
#endif
        }

        std::string ReadEnvironment(const char* name) {
#ifdef _WIN32
            char* value = nullptr;
            size_t length = 0;
            if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) return std::string();
            std::string result(value);
            free(value);
            return result;
#else
            const char* value = std::getenv(name);
            return value ? std::string(value) : std::string();
#endif
        }

        // "8.0.11" → {8,0,11}(数字以外が来たらそこで打ち切り)
        std::vector<int> ParseVersion(const std::string& text) {
            std::vector<int> parts;
            int current = 0;
            bool any = false;
            for (char c : text) {
                if (c >= '0' && c <= '9') {
                    current = current * 10 + (c - '0');
                    any = true;
                } else if (c == '.') {
                    parts.push_back(current);
                    current = 0;
                    any = false;
                } else {
                    break;
                }
            }
            if (any) parts.push_back(current);
            return parts;
        }

        // dotnetRoot/host/fxr/<一番新しい版>/hostfxr
        std::filesystem::path FindHostFxr(const std::filesystem::path& dotnetRoot) {
            std::error_code ec;
            const std::filesystem::path fxrDir = dotnetRoot / "host" / "fxr";
            std::filesystem::path best;
            std::vector<int> bestVersion;
            for (std::filesystem::directory_iterator it(fxrDir, ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->is_directory(ec)) continue;
                const std::filesystem::path candidate = it->path() / kHostFxrName;
                if (!std::filesystem::exists(candidate, ec)) continue;
                const std::vector<int> version = ParseVersion(it->path().filename().string());
                if (best.empty() || std::lexicographical_compare(bestVersion.begin(), bestVersion.end(), version.begin(), version.end())) {
                    best = candidate;
                    bestVersion = version;
                }
            }
            return best;
        }

    } // namespace

    std::filesystem::path ScriptHost::BundledDotnetRoot() {
#ifdef _WIN32
        std::vector<wchar_t> buffer(32768);
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0 || length >= buffer.size()) return std::filesystem::path();
        return std::filesystem::path(std::wstring(buffer.data(), length)).parent_path() / "dotnet";
#else
        std::error_code ec;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? std::filesystem::path() : self.parent_path() / "dotnet";
#endif
    }

    std::filesystem::path ScriptHost::FindHostFxrIn(const std::filesystem::path& dotnetRoot) {
        return FindHostFxr(dotnetRoot);
    }

    std::filesystem::path ScriptHost::FindDotnetRoot() {
        std::error_code ec;
        std::vector<std::filesystem::path> candidates;
        // パッケージ化で同梱したランタイム (遊ぶ PC に .NET が入っていなくても動くように、一番先に見る)
        const std::filesystem::path bundled = BundledDotnetRoot();
        if (!bundled.empty()) candidates.push_back(bundled);
        const std::string env = ReadEnvironment("DOTNET_ROOT");
        if (!env.empty()) candidates.emplace_back(env);
#ifdef _WIN32
        const std::string programFiles = ReadEnvironment("ProgramFiles");
        if (!programFiles.empty()) candidates.push_back(std::filesystem::path(programFiles) / "dotnet");
        candidates.emplace_back("C:/Program Files/dotnet");
#else
        candidates.emplace_back("/usr/lib/dotnet");
        candidates.emplace_back("/usr/share/dotnet");
        candidates.emplace_back("/usr/local/share/dotnet");
        const std::string home = ReadEnvironment("HOME");
        if (!home.empty()) candidates.push_back(std::filesystem::path(home) / ".dotnet");
#endif
        for (const auto& c : candidates) {
            if (!FindHostFxr(c).empty()) return c;
        }
        return std::filesystem::path();
    }

    std::filesystem::path ScriptHost::DotnetExecutable(const std::filesystem::path& dotnetRoot) {
        return dotnetRoot / kDotnetExe;
    }

    bool ScriptHost::Initialize(const std::filesystem::path& dotnetRoot,
        const std::filesystem::path& coreAssembly,
        const std::filesystem::path& runtimeConfig,
        const NativeApi& native,
        std::string& error) {
        if (ready_) return true;

        const std::filesystem::path fxrPath = FindHostFxr(dotnetRoot);
        if (fxrPath.empty()) {
            error = ".NET (hostfxr) が見つかりません: " + dotnetRoot.string();
            return false;
        }
        void* fxr = LoadLibraryAt(fxrPath);
        if (!fxr) {
            error = "hostfxr を読み込めません: " + fxrPath.string();
            return false;
        }

        auto initialize = reinterpret_cast<hostfxr_initialize_for_runtime_config_fn>(GetExport(fxr, "hostfxr_initialize_for_runtime_config"));
        auto getDelegate = reinterpret_cast<hostfxr_get_runtime_delegate_fn>(GetExport(fxr, "hostfxr_get_runtime_delegate"));
        auto close = reinterpret_cast<hostfxr_close_fn>(GetExport(fxr, "hostfxr_close"));
        if (!initialize || !getDelegate || !close) {
            error = "hostfxr の関数が見つかりません(.NET が古すぎる可能性があります)";
            return false;
        }

        hostfxr_handle context = nullptr;
        const int32_t rc = initialize(ToHostString(runtimeConfig).c_str(), nullptr, &context);
        if (rc < 0 || context == nullptr) {   // 0,1,2 は成功(負の値 = 0x8000xxxx のエラー)
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer), "0x%08x", static_cast<unsigned int>(rc));
            error = std::string(".NET ランタイムを起動できません (") + buffer + "): " + runtimeConfig.string();
            if (context) close(context);
            return false;
        }

        void* loadFn = nullptr;
        const int32_t rcDelegate = getDelegate(context, kHdtLoadAssemblyAndGetFunctionPointer, &loadFn);
        close(context);
        if (rcDelegate < 0 || loadFn == nullptr) {
            error = ".NET の読み込み関数を取得できません";
            return false;
        }
        auto loadAssembly = reinterpret_cast<load_assembly_and_get_function_pointer_fn>(loadFn);

        void* initFn = nullptr;
        const int32_t rcLoad = loadAssembly(
            ToHostString(coreAssembly).c_str(),
            ToHostString("EGGEngine.Bridge, EGGEngine.ScriptCore").c_str(),
            ToHostString("Initialize").c_str(),
            kUnmanagedCallersOnlyMethod,
            nullptr,
            &initFn);
        if (rcLoad < 0 || initFn == nullptr) {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer), "0x%08x", static_cast<unsigned int>(rcLoad));
            error = std::string("EGGEngine.ScriptCore を読み込めません (") + buffer + "): " + coreAssembly.string();
            return false;
        }

        NativeApi nativeCopy = native;
        nativeCopy.version = kScriptInteropVersion;
        nativeCopy.size = static_cast<int32_t>(sizeof(NativeApi));
        ManagedApi managed{};
        const int32_t rcInit = reinterpret_cast<bridge_initialize_fn>(initFn)(&nativeCopy, &managed);
        if (rcInit != 0) {
            error = "Bridge.Initialize が失敗しました (code " + std::to_string(rcInit) +
                ")。ScriptInterop.h と Interop.cs の内容が一致しているか確認してください";
            return false;
        }
        managed_ = managed;
        ready_ = true;
        return true;
    }

} // namespace EGGEngine::Scripting
