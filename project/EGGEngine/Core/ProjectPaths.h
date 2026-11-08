#pragma once
// ============================================================
// ProjectPaths : エンジンのフォルダと、開いているプロジェクトのフォルダ (Unity と同じ考え方)
//
//   ・エンジン (EngineRoot) : 起動したときの作業フォルダ。シェーダー・エンジンの画像・プリミティブ・Kit のスクリプトなどがある
//   ・プロジェクト (ProjectRoot) : ランチャーで選んだフォルダ。開くと作業フォルダをそこへ移すので、
//     "resources/..." "Assets/..." などの相対パスは全部プロジェクトの物になる
//   ・エンジンだけが使う物 (シェーダー・プリミティブ・エンジンの画像・エディタのアイコン・3D ロゴ) は、
//     エンジンのフォルダの EngineResources/ に全部まとめてある (ゲームの resources/ とは分ける)
//       EngineResources/Shaders/       : シェーダー (hlsl)
//       EngineResources/Primitives/    : プリミティブの白い画像・市松模様・Cube / Sphere の obj
//       EngineResources/Textures/      : エンジンの画像 (Logo / Intro / Splash / Editor のアイコン)
//       EngineResources/Logo3D/        : 起動の 3D ロゴ (形・粒子のデータと画像)
//   ・EngineResources (EngineFolders) は、プロジェクトの直下にジャンクション (フォルダへのリンク) を作ってエンジンのフォルダを見せる。
//     各自の PC のエンジンを指すので git には上げない (新しいプロジェクトの .gitignore に入れてある)。
//     開くたびに作り直すので、git から取ってきたプロジェクトでもそのまま開ける
//   ・プロジェクトの印 : 直下の EGGProject.json (名前・作ったエンジンの版)
// ============================================================
#include <filesystem>
#include <string>
#include <vector>

namespace EGGEngine::ProjectPaths {

    constexpr const char* kProjectFile = "EGGProject.json";
    constexpr const char* kEngineVersion = "1.0";

    // プロジェクトの中に、エンジンのフォルダへのリンクとして置く物
    inline const std::vector<std::string>& EngineFolders() {
        static const std::vector<std::string> folders = { "EngineResources" };
        return folders;
    }
    // 前の版で resources の中に作っていたリンク (開いたときに、リンクなら外す。本物のフォルダは触らない)
    inline const std::vector<std::string>& LegacyEngineLinks() {
        static const std::vector<std::string> links = {
            "resources/Shader", "resources/engine", "resources/EditorResources", "resources/primitives",
        };
        return links;
    }
    // 前の版のエンジンの物のパス ("resources/primitives/Checker.png" など) を、今の場所に読み替える。
    //   古いシーン・設定のファイルをそのまま開けるように (テクスチャ・モデル・起動画面のロゴを読む所で使う)
    inline std::string MapLegacyPath(const std::string& path) {
        struct Pair { const char* from; const char* to; };
        static const Pair kPairs[] = {
            { "resources/Shader/", "EngineResources/Shaders/" },
            { "resources/primitives/", "EngineResources/Primitives/" },
            { "resources/EditorResources/", "EngineResources/Textures/Editor/" },
            { "resources/engine/logo3d/", "EngineResources/Logo3D/" },
            { "resources/engine/logo/", "EngineResources/Textures/Logo/" },
            { "resources/engine/intro/", "EngineResources/Textures/Intro/" },
            { "resources/engine/splash/", "EngineResources/Textures/Splash/" },
            { "resources/engine/", "EngineResources/Textures/Logo/" },     // resources/engine/EGGEngineLogo.png
        };
        for (const Pair& p : kPairs) {
            const size_t length = std::char_traits<char>::length(p.from);
            if (path.size() > length && path.compare(0, length, p.from) == 0) return std::string(p.to) + path.substr(length);
        }
        return path;
    }
    // プロジェクトに無ければエンジンからコピーする物 (エンジンが既定で使うファイル)
    inline const std::vector<std::string>& EngineDefaultFiles() {
        static const std::vector<std::string> files = { "resources/circle.png" };
        return files;
    }

    // 起動したときの作業フォルダを、エンジンのフォルダとして覚える (EGGEngine::Initialize の最初)
    void CaptureEngineRoot();
    const std::filesystem::path& EngineRoot();
    // 今開いているプロジェクト (= 作業フォルダ)
    std::filesystem::path ProjectRoot();
    std::string ProjectName();

    // プロジェクトのフォルダか (EGGProject.json がある / または resources か Assets がある)
    bool LooksLikeProject(const std::filesystem::path& folder);
    // プロジェクトの名前 (EGGProject.json の name。無ければフォルダ名)
    std::string ReadProjectName(const std::filesystem::path& folder);

    // 開く : 作業フォルダを移し、エンジンのフォルダをつなぎ、EGGProject.json が無ければ作る。失敗したら false
    bool Open(const std::filesystem::path& folder, std::string& error);

    // ---- 最近開いたプロジェクト (%APPDATA%/EGGEngine/Projects.json) ----
    struct RecentProject {
        std::filesystem::path path;
        std::string name;
        long long lastOpened = 0;       // UNIX 時間 (秒)
    };
    std::vector<RecentProject> LoadRecent();
    void SaveRecent(const std::vector<RecentProject>& list);
    void AddRecent(const std::filesystem::path& folder);
    void RemoveRecent(const std::filesystem::path& folder);

    // 新しいプロジェクトの既定の場所 (ドキュメント/EGGEngine Projects)
    std::filesystem::path DefaultProjectsFolder();

    std::string ToUtf8(const std::filesystem::path& path);
    std::filesystem::path FromUtf8(const std::string& text);

} // namespace EGGEngine::ProjectPaths
