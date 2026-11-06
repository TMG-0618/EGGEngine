#pragma once
// ============================================================
// ProjectLauncher : 起動したときに出るランチャー (Unity Hub と同じ役割。エディタのビルドだけ)
//
//   ・最近開いたプロジェクトの一覧から開く / 既存のフォルダを開く / 新しく作る
//   ・新しいプロジェクト : ドキュメント/EGGEngine Projects/<名前> (場所は変えられる) に、
//       DemoScene (スカイボックス・真上からのライト・真ん中の Cube・-Z の斜め上から見るカメラ・市松模様の DemoField)、
//       Kit のスクリプト、シーン遷移、.gitignore を作る
//   ・起動の引数 -project "<フォルダ>" で、ランチャーを出さずにそのプロジェクトを開く (Visual Studio のデバッグ用)
//   ・エディタのメニュー File → 「プロジェクトを開く (ランチャー)」で、エディタを開き直してランチャーに戻る
// ============================================================
#ifdef EGG_EDITOR

#include <filesystem>
#include <string>

namespace EGGEngine::ProjectLauncher {

    // 起動の引数の -project "<フォルダ>" (無ければ空)
    std::filesystem::path ProjectFromCommandLine();

    // ランチャーを出して、プロジェクトを選んでもらう。開いたら true (作業フォルダはそのプロジェクトになっている)。
    // ウィンドウを閉じられたら false
    bool Run();

    // プロジェクトを開いた後に、プロジェクトの設定を読み直す (ProjectSettings・エディタの設定・ウィンドウの配置・タイトル)
    void OnProjectOpened();

    // 新しいプロジェクトを作って開く。失敗したら false
    bool CreateProject(const std::string& name, const std::filesystem::path& location, std::string& error);

    // エディタを開き直して、ランチャーに戻る
    void RelaunchToLauncher();

    // 新しいプロジェクトの DemoScene と同じ物 (スカイボックス・ライト・Cube・カメラ・市松模様の DemoField) を path に書く。
    // Project ウィンドウの「新しいシーン」もこれを使う
    bool WriteDemoScene(const std::string& path);

} // namespace EGGEngine::ProjectLauncher

#endif
