#include "UIPlatform.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <unordered_map>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "DirectXTex.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#ifdef EGG_EDITOR
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#endif

namespace EGGEngine {

    // EGGEngine.cpp
    bool IsEditorVisible();
    void RequestQuit();

    namespace UIPlatform {

        namespace {

            struct LoadedTexture {
                uint32_t handle = kInvalidTexture;
                float width = 0.0f;
                float height = 0.0f;
            };
            std::unordered_map<std::string, LoadedTexture> loadedTextures;
            std::vector<std::function<void()>> drawQueue;
            uint32_t textTextureSerial = 0;

            std::wstring ToWide(const std::string& utf8) {
                if (utf8.empty()) return std::wstring();
                const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
                if (length <= 0) return std::wstring();
                std::wstring wide(static_cast<size_t>(length), L'\0');
                MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), wide.data(), length);
                return wide;
            }

            bool HasImageExtension(const std::string& path) {
                std::string ext = std::filesystem::path(path).extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp";
            }

        } // namespace

        // ============================================================
        // 入力
        // ============================================================
        bool GetPointerPosition(Vector2& out) {
#ifdef EGG_EDITOR
            if (IsEditorVisible()) {
                // エディタ表示中、ゲーム画面は Game View ウィンドウの中に縮小表示されている
                GameViewWindow* view = Editor::GetInstance()->GetGameViewWindow();
                if (!view || !view->IsMouseOverGameImage()) return false;
                const ImVec2 position = view->GetMousePositionInGameView();
                const ImVec2 size = view->GetGameViewImageSize();
                if (size.x <= 0.0f || size.y <= 0.0f) return false;
                out = { position.x / size.x * kReferenceWidth, position.y / size.y * kReferenceHeight };
                return true;
            }
#endif
            const HWND hwnd = WindowApp::GetInstance()->GetHwnd();
            POINT point{};
            RECT client{};
            if (!hwnd || !GetCursorPos(&point) || !ScreenToClient(hwnd, &point)) return false;
            if (!GetClientRect(hwnd, &client) || client.right <= 0 || client.bottom <= 0) return false;
            if (point.x < 0 || point.y < 0 || point.x >= client.right || point.y >= client.bottom) return false;
            out = { static_cast<float>(point.x) / static_cast<float>(client.right) * kReferenceWidth,
                    static_cast<float>(point.y) / static_cast<float>(client.bottom) * kReferenceHeight };
            return true;
        }

        // ============================================================
        // テクスチャ
        // ============================================================
        bool LoadTexture(const std::string& path, uint32_t& outHandle, float& outWidth, float& outHeight) {
            if (path.empty()) return false;
            auto it = loadedTextures.find(path);
            if (it == loadedTextures.end()) {
                // 無いファイルや画像以外を TextureManager に渡すと assert で止まるので、ここで弾く
                std::error_code ec;
                if (!HasImageExtension(path) || !std::filesystem::is_regular_file(path, ec)) return false;

                LoadedTexture loaded;
                loaded.handle = TextureManager::Load(path);
                const D3D12_RESOURCE_DESC desc = TextureManager::GetInstance()->GetResourceDesc(loaded.handle);
                loaded.width = static_cast<float>(desc.Width);
                loaded.height = static_cast<float>(desc.Height);
                it = loadedTextures.emplace(path, loaded).first;
            }
            outHandle = it->second.handle;
            outWidth = it->second.width;
            outHeight = it->second.height;
            return true;
        }

        uint32_t CreateTextTexture(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, float& outWidth, float& outHeight) {
            outWidth = 0.0f;
            outHeight = 0.0f;

            std::wstring text = ToWide(utf8Text);
            if (text.empty()) text = L" ";
            const std::wstring font = ToWide(fontName);
            pixelSize = (std::clamp)(pixelSize, 4, 512);

            // ---- GDI でメモリ上のビットマップに文字を描く ----
            HDC screen = GetDC(nullptr);
            HDC dc = CreateCompatibleDC(screen);
            ReleaseDC(nullptr, screen);
            if (!dc) return kInvalidTexture;

            // 高さに負の値を渡すと「文字の高さ(ピクセル)」の指定になる。
            // ANTIALIASED_QUALITY : 縁を灰色の濃淡でなめらかにする(ClearType だと縁に色が付くので使わない)
            HFONT hFont = CreateFontW(-pixelSize, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE, font.empty() ? nullptr : font.c_str());
            HGDIOBJ oldFont = hFont ? SelectObject(dc, hFont) : nullptr;

            const UINT alignFlag = (align == 1) ? DT_CENTER : (align == 2 ? DT_RIGHT : DT_LEFT);
            const UINT format = DT_NOPREFIX | DT_NOCLIP | alignFlag;

            // 必要な大きさを測る(改行があれば複数行になる)
            RECT measured{ 0, 0, 0, 0 };
            DrawTextW(dc, text.c_str(), -1, &measured, format | DT_CALCRECT);
            constexpr int kPadding = 2;     // 縁がテクスチャの端で切れないための余白
            const int width = (std::clamp)(static_cast<int>(measured.right - measured.left) + kPadding * 2, 4, 4096);
            const int height = (std::clamp)(static_cast<int>(measured.bottom - measured.top) + kPadding * 2, 4, 4096);

            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = width;
            info.bmiHeader.biHeight = -height;      // 負 = 上の行から順に並ぶ
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);

            uint32_t handle = kInvalidTexture;
            if (bitmap && bits) {
                HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
                std::memset(bits, 0, static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(255, 255, 255));
                RECT area{ kPadding, kPadding, width - kPadding, height - kPadding };
                DrawTextW(dc, text.c_str(), -1, &area, format);
                GdiFlush();

                // ---- 黒地に白で描いた濃淡を「白い文字 + α」に変換して、テクスチャにする ----
                DirectX::ScratchImage image;
                if (SUCCEEDED(image.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
                    static_cast<size_t>(width), static_cast<size_t>(height), 1, 1))) {
                    const DirectX::Image* target = image.GetImage(0, 0, 0);
                    const uint8_t* source = static_cast<const uint8_t*>(bits);
                    for (int y = 0; y < height; ++y) {
                        const uint8_t* src = source + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
                        uint8_t* dst = target->pixels + static_cast<size_t>(y) * target->rowPitch;
                        for (int x = 0; x < width; ++x) {
                            const uint8_t coverage = (std::max)({ src[0], src[1], src[2] });    // B, G, R
                            dst[0] = 255;
                            dst[1] = 255;
                            dst[2] = 255;
                            dst[3] = coverage;
                            src += 4;
                            dst += 4;
                        }
                    }
                    handle = TextureManager::CreateFromImage(image, "<ui-text>#" + std::to_string(textTextureSerial++));
                    outWidth = static_cast<float>(width);
                    outHeight = static_cast<float>(height);
                }
                SelectObject(dc, oldBitmap);
            }

            if (bitmap) DeleteObject(bitmap);
            if (oldFont) SelectObject(dc, oldFont);
            if (hFont) DeleteObject(hFont);
            DeleteDC(dc);
            return handle;
        }

        void ReleaseTexture(uint32_t handle) {
            if (handle != kInvalidTexture) TextureManager::Release(handle);
        }

        // ============================================================
        // 描画
        // ============================================================
        void GetScreenSize(float& outWidth, float& outHeight) {
            auto* dx = DirectXCommon::GetInstance();
            outWidth = static_cast<float>(dx->GetBackBufferWidth());
            outHeight = static_cast<float>(dx->GetBackBufferHeight());
        }

        void BeginDraw() {
            // Sprite は Object3D 用の RootSignature を間借りして描く。PSO だけ αブレンド版に差し替える。
            // (深度は「テストあり・書き込みなし」。スプライトは一番手前(z = 0)に描かれるので、
            //   シーンの後に描けば必ず手前に出る)
            auto* dx = DirectXCommon::GetInstance();
            auto cmd = dx->GetCommandList();
            cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
            cmd->SetPipelineState(Model::GetBlendPipelineState(Model::BlendMode::kNormal));
        }

        void EndDraw() {
            auto* dx = DirectXCommon::GetInstance();
            dx->GetCommandList()->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
        }

        void QueueDraw(std::function<void()> draw) {
            if (draw) drawQueue.push_back(std::move(draw));
        }

        void FlushDrawQueue() {
            if (drawQueue.empty()) return;
            // 実行中に予約が増えても壊れないよう、取り出してから回す
            std::vector<std::function<void()>> queue;
            queue.swap(drawQueue);
            for (auto& draw : queue) draw();
        }

        // ============================================================
        // アプリ
        // ============================================================
        std::vector<std::string> GetSceneNames() {
            return SceneManager::GetSceneNames();
        }

        void RequestSceneChange(const std::string& sceneName) {
            SceneManager::GetInstance()->RequestChangeByName(sceneName);
        }

        void RequestQuit() {
            EGGEngine::RequestQuit();
        }

    } // namespace UIPlatform
} // namespace EGGEngine
