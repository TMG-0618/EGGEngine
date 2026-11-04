#pragma once
// ============================================================
// LauncherPreview : ランチャーでプロジェクトにカーソルを合わせたときに出す画像
//
//   ・Project Settings の launcherPreviewImage が空 (自動) のとき :
//       Start Scene (exe が最初に開くシーン) を Play したら、少し待ってから Game View を撮って
//       ProjectSettings::kAutoPreviewPath (Library/LauncherPreview.png) に保存する。
//       = ゲーム用カメラの最初の位置・向きから見た画面。デバッグカメラ (F1) を使っている間は撮らない
//   ・Project Settings の「今の Game View を撮る」: 今の画面を kManualPreviewPath に撮って、それをプレビューにする
//   ・画像は横 kWidth ピクセルに縮めた PNG
//
//   PreviewImage : 画像ファイルを ImGui で出すためのテクスチャ。ファイルが書き換わったら読み直す
//                  (ランチャーと Project Settings ウィンドウが使う)
// ============================================================
#ifdef EGG_EDITOR

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>

#include "externals/imgui/imgui.h"

namespace EGGEngine::LauncherPreview {

    constexpr uint32_t kWidth = 640;
    constexpr const char* kManualPreviewPath = "resources/ProjectSettings/LauncherPreview.png";

    // 毎フレーム呼ぶ (EGGEngine::Update の始め = 前のフレームの描画が終わった後)。自動の撮影と、頼まれた撮影をする
    void Tick();

    // 次の Tick で、今の Game View を path に撮る
    void Request(const std::string& path);

    // 今の Game View (Renderer のシーンの画面) を撮って、縮めた PNG を path に保存する。描画の途中に呼ばないこと
    bool CaptureGameView(const std::filesystem::path& path, std::string& error);

    // 最後の撮影の結果 (表示用)
    const std::string& LastMessage();

    // プロジェクトのフォルダ folder のプレビュー画像のファイル (設定の画像 → 自動の画像。どちらも無ければ空)
    std::filesystem::path FindPreviewFile(const std::filesystem::path& folder);

    // ============================================================
    // PreviewImage : 画像ファイル 1 枚分の ImGui のテクスチャ
    // ============================================================
    class PreviewImage {
    public:
        PreviewImage() = default;
        ~PreviewImage() = default;      // 終了時はエンジンの片付けに任せる (要らなくなったら Release を呼ぶ)
        PreviewImage(const PreviewImage&) = delete;
        PreviewImage& operator=(const PreviewImage&) = delete;

        // file の画像のテクスチャ (無ければ 0)。ファイルが変わっていたら読み直す (1 秒に 1 回だけ調べる)
        ImTextureID Get(const std::filesystem::path& file);
        // 幅 / 高さ
        float Aspect() const { return aspect_; }
        void Release();

    private:
        std::filesystem::path file_;
        std::filesystem::file_time_type time_{};
        std::chrono::steady_clock::time_point lastCheck_{};
        uint32_t handle_ = UINT32_MAX;
        ImTextureID texture_ = 0;
        float aspect_ = 16.0f / 9.0f;
    };

} // namespace EGGEngine::LauncherPreview

#endif
