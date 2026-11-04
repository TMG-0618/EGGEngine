#ifdef EGG_EDITOR

#include "EGGEngine/Editor/LauncherPreview.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include <d3d12.h>
#include "DirectXTex.h"
#include <externals/nlohmann/json.hpp>

#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/ImGuiManager/ImGuiManager.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Editor/SceneSwitcher.h"
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Camera/DebugCamera/DebugCamera.h"

namespace fs = std::filesystem;

namespace EGGEngine::LauncherPreview {

    namespace {
        constexpr int kWaitFrames = 20;     // Play を始めてから撮るまで (最初の数フレームは読み込み・フェードがあるので)

        std::string g_requestPath;
        std::string g_message;

        // 自動の撮影の状態
        bool g_wasPlaying = false;
        bool g_isStartScene = false;
        bool g_captured = false;
        int g_playFrames = 0;

        bool SameFile(const std::string& a, const std::string& b) {
            if (a.empty() || b.empty()) return false;
            std::error_code ec;
            if (fs::exists(ProjectPaths::FromUtf8(a), ec) && fs::exists(ProjectPaths::FromUtf8(b), ec)) {
                return fs::equivalent(ProjectPaths::FromUtf8(a), ProjectPaths::FromUtf8(b), ec);
            }
            return a == b;
        }

        bool DebugCameraActive() {
            DebugCamera* camera = Editor::GetInstance()->GetDebugCamera();
            return camera && camera->IsActive();
        }
    } // namespace

    void Request(const std::string& path) { g_requestPath = path; }

    const std::string& LastMessage() { return g_message; }

    void Tick() {
        // ---- 頼まれた撮影 (Project Settings のボタン) ----
        if (!g_requestPath.empty()) {
            const std::string path = g_requestPath;
            g_requestPath.clear();
            std::string error;
            g_message = CaptureGameView(ProjectPaths::FromUtf8(path), error) ? "撮りました : " + path : "撮れませんでした : " + error;
        }

        // ---- 自動 : Start Scene を Play したら、最初の画面を撮る ----
        const bool playing = SceneEditor::GetInstance()->IsPlaying();
        if (!playing) {
            g_wasPlaying = false;
            return;
        }
        if (!g_wasPlaying) {
            g_wasPlaying = true;
            g_playFrames = 0;
            g_captured = false;
            g_isStartScene = SameFile(SceneSwitcher::GetInstance()->GetCurrentDataScenePath(), SceneManager::StartScenePath(true));
        }
        ++g_playFrames;
        if (g_captured || g_playFrames < kWaitFrames) return;
        g_captured = true;
        if (!g_isStartScene || !ProjectSettings::Get().launcherPreviewImage.empty() || DebugCameraActive()) return;
        std::string error;
        if (!CaptureGameView(ProjectSettings::kAutoPreviewPath, error)) g_message = "プレビューを撮れませんでした : " + error;
    }

    bool CaptureGameView(const fs::path& path, std::string& error) {
        ID3D12Resource* source = Renderer::GetInstance()->GetSceneTexture().GetResource();
        if (!source) { error = "画面がありません"; return false; }

        // GPU の画面を読み戻す (フレームの間なので、シーンの画面は SRV の状態)
        DirectX::ScratchImage captured;
        HRESULT hr = DirectX::CaptureTexture(DirectXCommon::GetInstance()->GetCommandQueue().Get(), source, false, captured,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        if (FAILED(hr)) { error = "画面を読めませんでした"; return false; }
        const DirectX::Image* image = captured.GetImage(0, 0, 0);
        if (!image || image->width == 0 || image->height == 0) { error = "画面がありません"; return false; }

        // 8 bit の RGBA にそろえる
        DirectX::ScratchImage rgba;
        const DirectX::Image* current = image;
        if (image->format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && image->format != DXGI_FORMAT_R8G8B8A8_UNORM) {
            hr = DirectX::Convert(*image, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, rgba);
            if (FAILED(hr)) { error = "色の形式を変えられませんでした"; return false; }
            current = rgba.GetImage(0, 0, 0);
        }

        // 横 kWidth に縮める (縦は同じ比率)
        DirectX::ScratchImage resized;
        if (current->width > kWidth) {
            const size_t height = (std::max<size_t>)(1, current->height * kWidth / current->width);
            hr = DirectX::Resize(*current, kWidth, height, DirectX::TEX_FILTER_DEFAULT, resized);
            if (FAILED(hr)) { error = "縮められませんでした"; return false; }
            current = resized.GetImage(0, 0, 0);
        }

        // 透明にならないように、アルファは全部 1 にする
        DirectX::ScratchImage opaque;
        hr = opaque.InitializeFromImage(*current);
        if (FAILED(hr)) { error = "メモリが足りません"; return false; }
        const DirectX::Image* out = opaque.GetImage(0, 0, 0);
        for (size_t y = 0; y < out->height; ++y) {
            uint8_t* row = out->pixels + y * out->rowPitch;
            for (size_t x = 0; x < out->width; ++x) row[x * 4 + 3] = 255;
        }

        std::error_code ec;
        if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
        hr = DirectX::SaveToWICFile(*out, DirectX::WIC_FLAGS_FORCE_SRGB, DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), path.c_str());
        if (FAILED(hr)) { error = ProjectPaths::ToUtf8(path) + " に保存できませんでした"; return false; }
        return true;
    }

    fs::path FindPreviewFile(const fs::path& folder) {
        std::error_code ec;
        // 設定の画像 (そのプロジェクトの ProjectSettings.json を直接読む)
        for (const char* file : { ProjectSettings::kFilePath, ProjectSettings::kOldFilePath }) {
            std::ifstream in(folder / file);
            if (!in.is_open()) continue;
            const nlohmann::json root = nlohmann::json::parse(in, nullptr, false);
            if (root.is_object()) {
                const auto it = root.find("launcherPreviewImage");
                if (it != root.end() && it->is_string() && !it->get<std::string>().empty()) {
                    const fs::path image = folder / ProjectPaths::FromUtf8(it->get<std::string>());
                    if (fs::is_regular_file(image, ec)) return image;
                }
            }
            break;
        }
        const fs::path automatic = folder / ProjectSettings::kAutoPreviewPath;
        if (fs::is_regular_file(automatic, ec)) return automatic;
        return fs::path();
    }

    // ============================================================
    // PreviewImage
    // ============================================================
    void PreviewImage::Release() {
        if (texture_ != 0) ImGuiManager::GetInstance()->UnregisterTexture(texture_);
        if (handle_ != UINT32_MAX) TextureManager::Unload(handle_);
        texture_ = 0;
        handle_ = UINT32_MAX;
        file_.clear();
    }

    ImTextureID PreviewImage::Get(const fs::path& file) {
        const auto now = std::chrono::steady_clock::now();
        const bool sameFile = file == file_;
        if (sameFile && now - lastCheck_ < std::chrono::seconds(1)) return texture_;
        lastCheck_ = now;

        std::error_code ec;
        if (file.empty() || !fs::is_regular_file(file, ec)) {
            if (texture_ != 0 || !file_.empty()) Release();
            file_ = file;
            return 0;
        }
        const fs::file_time_type time = fs::last_write_time(file, ec);
        if (sameFile && texture_ != 0 && time == time_) return texture_;

        // 読み直す (同じ名前は TextureManager が使い回すので、先に返しておく)
        Release();
        file_ = file;
        time_ = time;
        handle_ = TextureManager::Load(ProjectPaths::ToUtf8(file));
        ID3D12Resource* resource = TextureManager::GetInstance()->GetResource(handle_);
        if (!resource) return 0;
        const D3D12_RESOURCE_DESC desc = TextureManager::GetInstance()->GetResourceDesc(handle_);
        aspect_ = desc.Height > 0 ? static_cast<float>(desc.Width) / static_cast<float>(desc.Height) : 16.0f / 9.0f;
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = desc.Format;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = desc.MipLevels;
        texture_ = ImGuiManager::GetInstance()->RegisterTexture(resource, srv);
        return texture_;
    }

} // namespace EGGEngine::LauncherPreview

#endif
