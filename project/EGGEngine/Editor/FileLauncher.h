#pragma once
// ============================================================
// FileLauncher : エディタから、ファイルを外のアプリで開く (Project ウィンドウのダブルクリック・右クリック)
//   json / スクリプト (.cs .cpp .h .hlsl など) : VSCode
//   画像 (.png .jpg .bmp .gif)                 : Windows のフォト
//   それ以外                                   : Windows の既定のアプリ
// ============================================================
#include <filesystem>
#include <string>

namespace EGGEngine {
namespace FileLauncher {

    // VSCode で開くファイルか (json・スクリプト・シェーダー・テキスト)
    bool IsTextFile(const std::filesystem::path& file);
    // フォトで開く画像か
    bool IsPhotoFile(const std::filesystem::path& file);

    // 種類に合わせたアプリで開く
    void Open(const std::filesystem::path& file);
    // VSCode で開く (Assets/Scripts の中なら Scripts フォルダ、それ以外はプロジェクトのフォルダをワークスペースにする)
    void OpenInVSCode(const std::filesystem::path& file);
    // Windows のフォトで開く (開けなければ既定のアプリ)
    void OpenInPhotos(const std::filesystem::path& file);
    // Windows の既定のアプリで開く
    void OpenWithDefaultApp(const std::filesystem::path& file);
    // エクスプローラーで、そのファイルを選んだ状態で開く
    void ShowInExplorer(const std::filesystem::path& file);
    // ファイルを Windows のごみ箱へ移す (ごみ箱から元に戻せる)。失敗したら false で、error に理由
    bool MoveToRecycleBin(const std::filesystem::path& file, std::string& error);
    // フォルダを Visual Studio で開く (フォルダを開く形。git のリポジトリを作る・コミットするのに使う)。
    // Visual Studio が見つからなければ false で、error に理由
    bool OpenFolderInVisualStudio(const std::filesystem::path& folder, std::string& error);

} // namespace FileLauncher
} // namespace EGGEngine
