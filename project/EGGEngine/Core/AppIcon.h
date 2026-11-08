#pragma once
// ============================================================
// AppIcon : exe とウィンドウのアイコン (Project Settings の appIcon)
//
//   ・ウィンドウ (タイトルバー・タスクバー) : 起動時に ApplyFromSettings で付ける。
//       パッケージ化した exe : exe に書き込んだアイコンを使う (resources に画像が無くてもよい)。
//       無ければ appIcon の画像ファイルから作る
//   ・exe のファイル (エクスプローラーでの見た目) : パッケージ化のときに WriteToExe で exe に書き込む
//       (16 / 24 / 32 / 48 / 64 / 256 ピクセル。256 は PNG のまま入れる)
//   画像は .png / .jpg / .bmp / .ico (正方形がよい。正方形でなければ、透明の余白を足して真ん中に置く)
// ============================================================
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <filesystem>
#include <string>

namespace EGGEngine::AppIcon {

    // 画像ファイル (UTF-8 のパス) をウィンドウのアイコンにする。失敗したら false
    bool ApplyToWindow(HWND hwnd, const std::string& imagePath);

    // ウィンドウのアイコンを、Project Settings の appIcon にする
    // (exe にアイコンが書き込まれていればそれを先に使う。どちらも無ければ何もしない)
    void ApplyFromSettings(HWND hwnd);

    // exe にアイコンを書き込む (パッケージ化)。失敗したら false で、error に理由
    bool WriteToExe(const std::filesystem::path& exe, const std::string& imagePath, std::string& error);

    // exe に書き込むアイコンの番号 (RT_GROUP_ICON の名前)
    constexpr WORD kIconGroupId = 1;

    // エディタ (エンジン本体) のアイコン : EGGEngine のエンブレム (エンジンのフォルダの中の画像)
    constexpr const char* kEditorIconPath = "EngineResources/Textures/Logo/EGGEngineIcon.png";

    // エディタのウィンドウのアイコン (exe に書き込んであればそれ、無ければ kEditorIconPath)。
    // プロジェクトを開く前 (作業フォルダがエンジンのフォルダの間) に呼ぶ
    void ApplyEditorIcon(HWND hwnd);

} // namespace EGGEngine::AppIcon
