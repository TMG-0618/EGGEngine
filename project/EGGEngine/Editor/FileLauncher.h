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

} // namespace FileLauncher
} // namespace EGGEngine
