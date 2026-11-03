#pragma once
// ============================================================
// ScriptHost
//   .NET ランタイム(hostfxr)をこのプロセスに読み込み、
//   EGGEngine.ScriptCore.dll の Bridge.Initialize を呼んで関数表を交換する。
//   .NET ランタイムは1プロセスにつき1回しか起動できないので、Initialize も1回だけ。
//   ※ エンジンの他の部分には依存しない(単体でテストできるようにしてある)
// ============================================================
#include <filesystem>
#include <string>
#include "EGGEngine/Scripting/ScriptInterop.h"

namespace EGGEngine::Scripting {

    class ScriptHost {
    public:
        // dotnet のインストール先。見つからなければ空
        //   探す順 : exe と同じ場所の dotnet フォルダ (パッケージ化で同梱したランタイム) → DOTNET_ROOT → 既定の場所
        static std::filesystem::path BundledDotnetRoot();       // exe と同じ場所の dotnet フォルダ (あるかどうかは見ない)
        // 指定した dotnet の場所の host/fxr の中で、一番新しい版の hostfxr (無ければ空)
        static std::filesystem::path FindHostFxrIn(const std::filesystem::path& dotnetRoot);
        static std::filesystem::path FindDotnetRoot();
        // dotnet 本体の実行ファイル(dotnet.exe)
        static std::filesystem::path DotnetExecutable(const std::filesystem::path& dotnetRoot);

        // coreAssembly    : EGGEngine.ScriptCore.dll
        // runtimeConfig   : EGGEngine.ScriptCore.runtimeconfig.json
        // native          : C# から呼ばれる関数表(C# 側にコピーされる)
        bool Initialize(const std::filesystem::path& dotnetRoot,
            const std::filesystem::path& coreAssembly,
            const std::filesystem::path& runtimeConfig,
            const NativeApi& native,
            std::string& error);

        bool IsReady() const { return ready_; }
        const ManagedApi& Api() const { return managed_; }

    private:
        bool ready_ = false;
        ManagedApi managed_{};
    };

} // namespace EGGEngine::Scripting
