#include "EGGEngine/Core/AppIcon.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include <d3d12.h>
#include "DirectXTex.h"

#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Core/ProjectSettings.h"

namespace fs = std::filesystem;

namespace EGGEngine::AppIcon {

    namespace {

        // 画像を読んで、BGRA 8 bit の正方形にする (正方形でなければ、透明の余白を足して真ん中に置く)
        bool LoadSquare(const fs::path& file, DirectX::ScratchImage& out, std::string& error) {
            DirectX::ScratchImage loaded;
            HRESULT hr = DirectX::LoadFromWICFile(file.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, loaded);
            if (FAILED(hr)) { error = "画像を読めませんでした : " + ProjectPaths::ToUtf8(file); return false; }
            const DirectX::Image* image = loaded.GetImage(0, 0, 0);
            if (!image || image->width == 0 || image->height == 0) { error = "画像が空です"; return false; }

            DirectX::ScratchImage bgra;
            if (image->format != DXGI_FORMAT_B8G8R8A8_UNORM) {
                hr = DirectX::Convert(*image, DXGI_FORMAT_B8G8R8A8_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, bgra);
                if (FAILED(hr)) { error = "画像の形式を変えられませんでした"; return false; }
                image = bgra.GetImage(0, 0, 0);
            }

            const size_t side = (std::max)(image->width, image->height);
            hr = out.Initialize2D(DXGI_FORMAT_B8G8R8A8_UNORM, side, side, 1, 1);
            if (FAILED(hr)) { error = "メモリが足りません"; return false; }
            const DirectX::Image* square = out.GetImage(0, 0, 0);
            std::memset(square->pixels, 0, square->slicePitch);       // 透明
            const size_t offsetX = (side - image->width) / 2;
            const size_t offsetY = (side - image->height) / 2;
            for (size_t y = 0; y < image->height; ++y) {
                std::memcpy(square->pixels + (y + offsetY) * square->rowPitch + offsetX * 4, image->pixels + y * image->rowPitch, image->width * 4);
            }
            return true;
        }

        // size x size に縮めた (広げた) BGRA の画素 (上の行から)
        bool Pixels(const DirectX::ScratchImage& square, size_t size, std::vector<uint8_t>& out) {
            const DirectX::Image* source = square.GetImage(0, 0, 0);
            DirectX::ScratchImage resized;
            const DirectX::Image* image = source;
            if (source->width != size) {
                if (FAILED(DirectX::Resize(*source, size, size, DirectX::TEX_FILTER_DEFAULT, resized))) return false;
                image = resized.GetImage(0, 0, 0);
            }
            out.resize(size * size * 4);
            for (size_t y = 0; y < size; ++y) std::memcpy(out.data() + y * size * 4, image->pixels + y * image->rowPitch, size * 4);
            return true;
        }

        HICON MakeIcon(const std::vector<uint8_t>& bgra, int size) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = size;
            info.bmiHeader.biHeight = -size;      // 上の行から
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!color || !bits) return nullptr;
            std::memcpy(bits, bgra.data(), bgra.size());
            HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
            ICONINFO icon{};
            icon.fIcon = TRUE;
            icon.hbmColor = color;
            icon.hbmMask = mask;
            HICON result = CreateIconIndirect(&icon);
            DeleteObject(color);
            if (mask) DeleteObject(mask);
            return result;
        }

        // RT_ICON 1 枚分 (BITMAPINFOHEADER + 色 (下の行から) + マスク)
        std::vector<uint8_t> MakeDib(const std::vector<uint8_t>& bgra, size_t size) {
            const size_t maskRow = ((size + 31) / 32) * 4;
            BITMAPINFOHEADER header{};
            header.biSize = sizeof(BITMAPINFOHEADER);
            header.biWidth = static_cast<LONG>(size);
            header.biHeight = static_cast<LONG>(size * 2);     // 色とマスクの 2 枚分
            header.biPlanes = 1;
            header.biBitCount = 32;
            header.biCompression = BI_RGB;
            header.biSizeImage = static_cast<DWORD>(size * size * 4 + maskRow * size);
            std::vector<uint8_t> data(sizeof(header) + header.biSizeImage, 0);
            std::memcpy(data.data(), &header, sizeof(header));
            uint8_t* pixels = data.data() + sizeof(header);
            uint8_t* mask = pixels + size * size * 4;
            for (size_t y = 0; y < size; ++y) {
                const size_t row = size - 1 - y;     // 下の行から
                std::memcpy(pixels + row * size * 4, bgra.data() + y * size * 4, size * 4);
                for (size_t x = 0; x < size; ++x) {
                    if (bgra[(y * size + x) * 4 + 3] == 0) mask[row * maskRow + x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
                }
            }
            return data;
        }

        bool MakePng(const std::vector<uint8_t>& bgra, size_t size, std::vector<uint8_t>& out) {
            DirectX::Image image{};
            image.width = size;
            image.height = size;
            image.format = DXGI_FORMAT_B8G8R8A8_UNORM;
            image.rowPitch = size * 4;
            image.slicePitch = size * size * 4;
            image.pixels = const_cast<uint8_t*>(bgra.data());
            DirectX::Blob blob;
            if (FAILED(DirectX::SaveToWICMemory(image, DirectX::WIC_FLAGS_NONE, DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), blob))) return false;
            const uint8_t* p = static_cast<const uint8_t*>(blob.GetBufferPointer());
            out.assign(p, p + blob.GetBufferSize());
            return true;
        }

        HICON g_big = nullptr;
        HICON g_small = nullptr;

        void SetIcons(HWND hwnd, HICON bigIconIn, HICON smallIconIn) {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIconIn));
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIconIn));
            if (g_big && g_big != bigIconIn) DestroyIcon(g_big);
            if (g_small && g_small != smallIconIn) DestroyIcon(g_small);
            g_big = bigIconIn;
            g_small = smallIconIn;
        }

        void IconSizes(HWND hwnd, int& bigSize, int& smallSize) {
            const UINT dpi = GetDpiForWindow(hwnd);
            const float scale = dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
            bigSize = (std::min)(256, static_cast<int>(GetSystemMetrics(SM_CXICON) * scale * 2.0f));
            smallSize = (std::min)(256, static_cast<int>(GetSystemMetrics(SM_CXSMICON) * scale));
        }

#pragma pack(push, 2)
        struct GroupHeader {
            WORD reserved;
            WORD type;          // 1 = アイコン
            WORD count;
        };
        struct GroupEntry {
            BYTE width;         // 256 は 0
            BYTE height;
            BYTE colorCount;
            BYTE reserved;
            WORD planes;
            WORD bitCount;
            DWORD bytesInRes;
            WORD id;            // RT_ICON の番号
        };
#pragma pack(pop)

    } // namespace

    bool ApplyToWindow(HWND hwnd, const std::string& imagePath) {
        if (!hwnd || imagePath.empty()) return false;
        DirectX::ScratchImage square;
        std::string error;
        if (!LoadSquare(ProjectPaths::FromUtf8(imagePath), square, error)) return false;
        int bigSize = 64, smallSize = 16;
        IconSizes(hwnd, bigSize, smallSize);
        std::vector<uint8_t> pixels;
        HICON bigIcon = Pixels(square, static_cast<size_t>(bigSize), pixels) ? MakeIcon(pixels, bigSize) : nullptr;
        HICON smallIcon = Pixels(square, static_cast<size_t>(smallSize), pixels) ? MakeIcon(pixels, smallSize) : nullptr;
        if (!bigIcon && !smallIcon) return false;
        SetIcons(hwnd, bigIcon, smallIcon);
        return true;
    }

    void ApplyFromSettings(HWND hwnd) {
        if (!hwnd) return;
        // パッケージ化した exe : 書き込んだアイコン
        HINSTANCE instance = GetModuleHandleW(nullptr);
        if (FindResourceW(instance, MAKEINTRESOURCEW(kIconGroupId), RT_GROUP_ICON)) {
            int bigSize = 64, smallSize = 16;
            IconSizes(hwnd, bigSize, smallSize);
            HICON bigIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(kIconGroupId), IMAGE_ICON, bigSize, bigSize, 0));
            HICON smallIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(kIconGroupId), IMAGE_ICON, smallSize, smallSize, 0));
            if (bigIcon || smallIcon) {
                SetIcons(hwnd, bigIcon, smallIcon);
                return;
            }
        }
        // 画像ファイルから
        const std::string& image = ProjectSettings::Get().appIcon;
        std::error_code ec;
        if (!image.empty() && fs::is_regular_file(ProjectPaths::FromUtf8(image), ec)) ApplyToWindow(hwnd, image);
    }

    void ApplyEditorIcon(HWND hwnd) {
        if (!hwnd) return;
        // 配布したエディタ : 書き出すときに exe に書き込んだエンブレム
        HINSTANCE instance = GetModuleHandleW(nullptr);
        if (FindResourceW(instance, MAKEINTRESOURCEW(kIconGroupId), RT_GROUP_ICON)) {
            int bigSize = 64, smallSize = 16;
            IconSizes(hwnd, bigSize, smallSize);
            HICON bigIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(kIconGroupId), IMAGE_ICON, bigSize, bigSize, 0));
            HICON smallIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(kIconGroupId), IMAGE_ICON, smallSize, smallSize, 0));
            if (bigIcon || smallIcon) {
                SetIcons(hwnd, bigIcon, smallIcon);
                return;
            }
        }
        // Visual Studio でビルドしたエディタ : エンジンのフォルダの画像から
        std::error_code ec;
        if (fs::is_regular_file(kEditorIconPath, ec)) ApplyToWindow(hwnd, kEditorIconPath);
    }

    bool WriteToExe(const fs::path& exe, const std::string& imagePath, std::string& error) {
        // 裏のスレッドから呼ばれる (パッケージ化) ので、WIC を使う前に COM を用意する
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

        bool ok = false;
        do {
            DirectX::ScratchImage square;
            if (!LoadSquare(ProjectPaths::FromUtf8(imagePath), square, error)) break;

            static const size_t kSizes[] = { 16, 24, 32, 48, 64, 256 };
            std::vector<std::vector<uint8_t>> images;
            std::vector<GroupEntry> entries;
            bool failed = false;
            for (size_t i = 0; i < std::size(kSizes); ++i) {
                const size_t size = kSizes[i];
                std::vector<uint8_t> pixels;
                std::vector<uint8_t> data;
                if (!Pixels(square, size, pixels)) { failed = true; break; }
                if (size >= 256) { if (!MakePng(pixels, size, data)) { failed = true; break; } }
                else data = MakeDib(pixels, size);
                GroupEntry e{};
                e.width = static_cast<BYTE>(size >= 256 ? 0 : size);
                e.height = e.width;
                e.planes = 1;
                e.bitCount = 32;
                e.bytesInRes = static_cast<DWORD>(data.size());
                e.id = static_cast<WORD>(i + 1);
                entries.push_back(e);
                images.push_back(std::move(data));
            }
            if (failed) { error = "アイコンの画像を作れませんでした"; break; }

            std::vector<uint8_t> group(sizeof(GroupHeader) + sizeof(GroupEntry) * entries.size());
            GroupHeader header{ 0, 1, static_cast<WORD>(entries.size()) };
            std::memcpy(group.data(), &header, sizeof(header));
            std::memcpy(group.data() + sizeof(header), entries.data(), sizeof(GroupEntry) * entries.size());

            HANDLE update = BeginUpdateResourceW(exe.c_str(), FALSE);
            if (!update) { error = "exe を開けませんでした (起動したままになっていませんか)"; break; }
            const WORD language = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
            bool written = true;
            for (size_t i = 0; i < images.size() && written; ++i) {
                written = UpdateResourceW(update, RT_ICON, MAKEINTRESOURCEW(entries[i].id), language,
                    images[i].data(), static_cast<DWORD>(images[i].size())) != FALSE;
            }
            if (written) {
                written = UpdateResourceW(update, RT_GROUP_ICON, MAKEINTRESOURCEW(kIconGroupId), language,
                    group.data(), static_cast<DWORD>(group.size())) != FALSE;
            }
            if (!EndUpdateResourceW(update, written ? FALSE : TRUE) || !written) { error = "exe にアイコンを書き込めませんでした"; break; }
            ok = true;
        } while (false);

        if (SUCCEEDED(com)) CoUninitialize();
        return ok;
    }

} // namespace EGGEngine::AppIcon
