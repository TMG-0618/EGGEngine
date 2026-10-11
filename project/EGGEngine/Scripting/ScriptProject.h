#pragma once
// ============================================================
// ScriptProject
//   C# スクリプトまわりのフォルダ構成と、自動生成するファイル(csproj / 新規スクリプトのひな形)。
//
//   Assets/Scripts/*.cs                       … ゲームのスクリプト(ここに New Component で作られる)
//   Assets/Scripts/GameScripts.csproj         … 自動生成(VSCode の補完用 / ビルド用)
//   EGGEngine/Scripting/Managed/*.cs          … エンジン側の C# API(Component, Input, Vector3 …)
//   EGGEngine/Scripting/Managed/EGGEngine.ScriptCore.csproj … 自動生成
//   Library/ScriptAssemblies/                 … ビルド結果(GameScripts.dll, EGGEngine.ScriptCore.dll)
//   Library/ScriptRuntime/                    … 実行中に使う ScriptCore のコピー(ビルドで上書きできるように)
//   ../generated/obj/Scripts/                 … dotnet build の中間ファイル(obj)。ソースのフォルダには作らない
//
//   ※ エンジンの他の部分には依存しない(単体でテストできるようにしてある)
// ============================================================
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace EGGEngine::Scripting::Project {

    inline const char* kScriptsDir = "Assets/Scripts";
    inline const char* kCoreDir = "EGGEngine/Scripting/Managed";
    inline const char* kGameCsproj = "Assets/Scripts/GameScripts.csproj";
    inline const char* kCoreCsproj = "EGGEngine/Scripting/Managed/EGGEngine.ScriptCore.csproj";
    inline const char* kOutputDir = "Library/ScriptAssemblies";
    inline const char* kRuntimeDir = "Library/ScriptRuntime";
    inline const char* kBuildLog = "Library/ScriptAssemblies/build.log";
    inline const char* kGameAssemblyName = "GameScripts";
    inline const char* kCoreAssemblyName = "EGGEngine.ScriptCore";

    // "8.0.404" → "net8.0"
    inline std::string TargetFrameworkFromSdkVersion(const std::string& sdkVersion) {
        int major = 0;
        for (char c : sdkVersion) {
            if (c < '0' || c > '9') break;
            major = major * 10 + (c - '0');
        }
        if (major < 6) major = 8;
        return "net" + std::to_string(major) + ".0";
    }

    inline std::string CoreCsproj(const std::string& tfm) {
        std::ostringstream s;
        s << "<!-- EGGEngine が自動生成するファイルです。編集しても上書きされます -->\n"
             "<Project>\n"
             "  <!-- 中間ファイル(obj)はリポジトリ直下の generated/obj に出す。ソースのフォルダを汚さないため -->\n"
             "  <PropertyGroup>\n"
             "    <BaseIntermediateOutputPath>$(MSBuildThisFileDirectory)../../../../generated/obj/Scripts/EGGEngine.ScriptCore/</BaseIntermediateOutputPath>\n"
             "  </PropertyGroup>\n"
             "  <Import Project=\"Sdk.props\" Sdk=\"Microsoft.NET.Sdk\" />\n"
             "  <PropertyGroup>\n"
             "    <TargetFramework>" << tfm << "</TargetFramework>\n"
             "    <AssemblyName>" << kCoreAssemblyName << "</AssemblyName>\n"
             "    <RootNamespace>EGGEngine</RootNamespace>\n"
             "    <Nullable>disable</Nullable>\n"
             "    <ImplicitUsings>disable</ImplicitUsings>\n"
             "    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>\n"
             "    <EnableDynamicLoading>true</EnableDynamicLoading>\n"
             "    <RollForward>Major</RollForward>\n"
             "    <Deterministic>true</Deterministic>\n"
             "    <NuGetAudit>false</NuGetAudit>\n"
             "    <DefaultItemExcludes>$(DefaultItemExcludes);obj/**;bin/**</DefaultItemExcludes>\n"
             "    <OutputPath>$(MSBuildThisFileDirectory)../../../Library/ScriptAssemblies/</OutputPath>\n"
             "    <AppendTargetFrameworkToOutputPath>false</AppendTargetFrameworkToOutputPath>\n"
             "    <AppendRuntimeIdentifierToOutputPath>false</AppendRuntimeIdentifierToOutputPath>\n"
             "  </PropertyGroup>\n"
             "  <Import Project=\"Sdk.targets\" Sdk=\"Microsoft.NET.Sdk\" />\n"
             "</Project>\n";
        return s.str();
    }

    inline std::string GameCsproj(const std::string& tfm) {
        std::ostringstream s;
        s << "<!-- EGGEngine が自動生成するファイルです。編集しても上書きされます -->\n"
             "<Project>\n"
             "  <!-- 中間ファイル(obj)はリポジトリ直下の generated/obj に出す。ソースのフォルダを汚さないため -->\n"
             "  <PropertyGroup>\n"
             "    <BaseIntermediateOutputPath>$(MSBuildThisFileDirectory)../../../generated/obj/Scripts/GameScripts/</BaseIntermediateOutputPath>\n"
             "  </PropertyGroup>\n"
             "  <Import Project=\"Sdk.props\" Sdk=\"Microsoft.NET.Sdk\" />\n"
             "  <PropertyGroup>\n"
             "    <TargetFramework>" << tfm << "</TargetFramework>\n"
             "    <AssemblyName>" << kGameAssemblyName << "</AssemblyName>\n"
             "    <RootNamespace></RootNamespace>\n"
             "    <Nullable>disable</Nullable>\n"
             "    <ImplicitUsings>enable</ImplicitUsings>\n"
             "    <LangVersion>latest</LangVersion>\n"
             "    <Deterministic>true</Deterministic>\n"
             "    <NuGetAudit>false</NuGetAudit>\n"
             "    <!-- CS0649: Inspector から入るので代入していないフィールドの警告は出さない / IDE0051: Start などが未使用扱いになるのを止める -->\n"
             "    <NoWarn>$(NoWarn);CS0649;CS0169;CS0414;IDE0051;IDE0044</NoWarn>\n"
             "    <DefaultItemExcludes>$(DefaultItemExcludes);obj/**;bin/**</DefaultItemExcludes>\n"
             "    <OutputPath>$(MSBuildThisFileDirectory)../../Library/ScriptAssemblies/</OutputPath>\n"
             "    <AppendTargetFrameworkToOutputPath>false</AppendTargetFrameworkToOutputPath>\n"
             "    <AppendRuntimeIdentifierToOutputPath>false</AppendRuntimeIdentifierToOutputPath>\n"
             "  </PropertyGroup>\n"
             "  <ItemGroup>\n"
             "    <ProjectReference Include=\"../../EGGEngine/Scripting/Managed/EGGEngine.ScriptCore.csproj\">\n"
             "      <Private>false</Private>\n"
             "    </ProjectReference>\n"
             "  </ItemGroup>\n"
             "  <Import Project=\"Sdk.targets\" Sdk=\"Microsoft.NET.Sdk\" />\n"
             "</Project>\n";
        return s.str();
    }

    // New Component で作るファイルの中身
    inline std::string NewComponentSource(const std::string& className) {
        std::ostringstream s;
        s << "using EGGEngine;\n"
             "\n"
             "public class " << className << " : Component\n"
             "{\n"
             "    // public なフィールドは Inspector に表示され、シーンに保存されます\n"
             "    // (使える型: float, int, bool, string, Vector3, Color, KeyCode, GameObject)\n"
             "    public float speed = 1.0f;\n"
             "\n"
             "    // Play 開始時に1回呼ばれます\n"
             "    void Start()\n"
             "    {\n"
             "    }\n"
             "\n"
             "    // 毎フレーム呼ばれます(前のフレームからの経過秒は Time.deltaTime)\n"
             "    void Update()\n"
             "    {\n"
             "    }\n"
             "}\n";
        return s.str();
    }

    // C# のクラス名として使えるか(英字 / _ で始まり、英数字 / _ だけ)
    inline bool IsValidClassName(const std::string& name) {
        if (name.empty() || name.size() > 64) return false;
        const unsigned char first = static_cast<unsigned char>(name[0]);
        if (!(std::isalpha(first) || first == '_')) return false;
        for (char c : name) {
            const unsigned char u = static_cast<unsigned char>(c);
            if (u >= 0x80 || !(std::isalnum(u) || u == '_')) return false;
        }
        static const char* kReserved[] = {
            "Component", "GameObject", "Transform", "Vector2", "Vector3", "Color", "Mathf", "Input",
            "Time", "Debug", "SceneManager", "KeyCode", "GamePadButton", "Bridge", "Native",
            "class", "public", "private", "void", "int", "float", "bool", "string", "object", "new", "return",
        };
        for (const char* r : kReserved) {
            if (name == r) return false;
        }
        return true;
    }

    // 内容が変わったときだけ書く(タイムスタンプが変わると毎回ビルドし直しになるため)
    inline bool WriteIfChanged(const std::filesystem::path& path, const std::string& content) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            std::ifstream in(path, std::ios::binary);
            std::ostringstream current;
            current << in.rdbuf();
            if (current.str() == content) return true;
        }
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << content;
        return static_cast<bool>(out);
    }

} // namespace EGGEngine::Scripting::Project
