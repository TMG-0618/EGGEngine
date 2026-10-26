#include "UIPlatform.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "DirectXTex.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/SceneManager/SceneTransition.h"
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

            std::string ToUtf8(const std::wstring& wide) {
                if (wide.empty()) return std::string();
                const int length = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
                if (length <= 0) return std::string();
                std::string utf8(static_cast<size_t>(length), '\0');
                WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), utf8.data(), length, nullptr, nullptr);
                return utf8;
            }

            // ---- フォントファイルの name テーブルから、フォント名 (ファミリー名) を読む ----
            //   TrueType / OpenType の決まった形を読むだけ。.ttc (複数入り) は最初のフォントを使う
            uint16_t ReadU16(const std::vector<uint8_t>& b, size_t at) {
                return at + 2 <= b.size() ? static_cast<uint16_t>((b[at] << 8) | b[at + 1]) : 0;
            }
            uint32_t ReadU32(const std::vector<uint8_t>& b, size_t at) {
                return at + 4 <= b.size()
                    ? (static_cast<uint32_t>(b[at]) << 24) | (static_cast<uint32_t>(b[at + 1]) << 16) |
                      (static_cast<uint32_t>(b[at + 2]) << 8) | static_cast<uint32_t>(b[at + 3])
                    : 0;
            }

            std::wstring ReadFontFamilyName(const std::vector<uint8_t>& b) {
                size_t font = 0;
                if (b.size() >= 16 && b[0] == 't' && b[1] == 't' && b[2] == 'c' && b[3] == 'f') font = ReadU32(b, 12);
                const uint16_t numTables = ReadU16(b, font + 4);
                size_t nameTable = 0;
                for (uint16_t i = 0; i < numTables; ++i) {
                    const size_t record = font + 12 + static_cast<size_t>(i) * 16;
                    if (record + 16 > b.size()) break;
                    if (b[record] == 'n' && b[record + 1] == 'a' && b[record + 2] == 'm' && b[record + 3] == 'e') {
                        nameTable = ReadU32(b, record + 8);
                        break;
                    }
                }
                if (nameTable == 0) return std::wstring();

                const uint16_t count = ReadU16(b, nameTable + 2);
                const size_t strings = nameTable + ReadU16(b, nameTable + 4);
                // nameID 1 (ファミリー名) を探す。Windows 用 (platform 3) の英語名 > Windows 用のどれか > Mac 用 (ASCII)
                std::wstring windowsAny, mac;
                for (uint16_t i = 0; i < count; ++i) {
                    const size_t r = nameTable + 6 + static_cast<size_t>(i) * 12;
                    if (r + 12 > b.size()) break;
                    const uint16_t platform = ReadU16(b, r), language = ReadU16(b, r + 4), nameId = ReadU16(b, r + 6);
                    const uint16_t length = ReadU16(b, r + 8), offset = ReadU16(b, r + 10);
                    if (nameId != 1 || strings + offset + length > b.size()) continue;
                    if (platform == 3) {
                        std::wstring name;
                        for (size_t k = 0; k + 1 < length; k += 2) name.push_back(static_cast<wchar_t>(ReadU16(b, strings + offset + k)));
                        if (language == 0x0409) return name;
                        if (windowsAny.empty()) windowsAny = name;
                    } else if (platform == 1 && mac.empty()) {
                        for (size_t k = 0; k < length; ++k) mac.push_back(static_cast<wchar_t>(b[strings + offset + k]));
                    }
                }
                return !windowsAny.empty() ? windowsAny : mac;
            }

            // GDI で使うフォントを作る (高さに負の値 = 文字の高さをピクセルで指定)。
            // ANTIALIASED_QUALITY : 縁を灰色の濃淡でなめらかにする(ClearType だと縁に色が付くので使わない)
            HFONT CreateUIFont(const std::wstring& font, int pixelSize, bool bold) {
                return CreateFontW(-pixelSize, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                    DEFAULT_PITCH | FF_DONTCARE, font.empty() ? nullptr : font.c_str());
            }

            // 黒地に白で描いた 32bit のビットマップ (B, G, R, x) から、文字の濃さ (0〜255) を取り出す
            std::vector<uint8_t> ReadCoverage(const void* bits, int width, int height) {
                std::vector<uint8_t> coverage(static_cast<size_t>(width) * static_cast<size_t>(height));
                const uint8_t* src = static_cast<const uint8_t*>(bits);
                for (size_t i = 0; i < coverage.size(); ++i, src += 4) coverage[i] = (std::max)({ src[0], src[1], src[2] });
                return coverage;
            }

            // 濃さを「白 + α」のテクスチャにする (色は描画時に掛ける)
            uint32_t MakeAlphaTexture(const std::vector<uint8_t>& coverage, int width, int height) {
                DirectX::ScratchImage image;
                if (FAILED(image.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
                    static_cast<size_t>(width), static_cast<size_t>(height), 1, 1))) return kInvalidTexture;
                const DirectX::Image* target = image.GetImage(0, 0, 0);
                for (int y = 0; y < height; ++y) {
                    const uint8_t* src = coverage.data() + static_cast<size_t>(y) * static_cast<size_t>(width);
                    uint8_t* dst = target->pixels + static_cast<size_t>(y) * target->rowPitch;
                    for (int x = 0; x < width; ++x, dst += 4) {
                        dst[0] = 255;
                        dst[1] = 255;
                        dst[2] = 255;
                        dst[3] = src[x];
                    }
                }
                return TextureManager::CreateFromImage(image, "<ui-text>#" + std::to_string(textTextureSerial++));
            }

            // 縁取り用: 文字の形を radius ピクセル太らせる (縁はなめらかに薄くする)。
            // regions の四角の中だけで処理する (文字アトラスで、隣の文字の cell にはみ出さないように)
            struct Region { int left, top, right, bottom; };
            // 文字の画像の周りに空ける余白: はみ出して描かれる分(文字の大きさの 1/4)+ 縁取りの太さ + 1
            int TextPadding(int pixelSize, int outlinePx) {
                return (std::max)(2, pixelSize / 4) + outlinePx + 1;
            }

            std::vector<uint8_t> DilateCoverage(const std::vector<uint8_t>& src, int width, int height, int radius,
                const std::vector<Region>& regions) {
                std::vector<uint8_t> out(src.size(), 0);
                struct Offset { int dx, dy; float weight; };
                std::vector<Offset> disk;
                const int reach = radius + 1;
                for (int dy = -reach; dy <= reach; ++dy) {
                    for (int dx = -reach; dx <= reach; ++dx) {
                        const float distance = std::sqrt(static_cast<float>(dx * dx + dy * dy));
                        const float weight = (std::clamp)(static_cast<float>(radius) + 1.0f - distance, 0.0f, 1.0f);
                        if (weight > 0.0f) disk.push_back({ dx, dy, weight });
                    }
                }
                for (const Region& r : regions) {
                    const int left = (std::max)(r.left, 0), top = (std::max)(r.top, 0);
                    const int right = (std::min)(r.right, width), bottom = (std::min)(r.bottom, height);
                    for (int y = top; y < bottom; ++y) {
                        for (int x = left; x < right; ++x) {
                            const uint8_t c = src[static_cast<size_t>(y) * width + x];
                            if (c == 0) continue;
                            // 濃さのある点から、周りへ円形に広げる (重なった所は濃い方)
                            for (const Offset& o : disk) {
                                const int nx = x + o.dx, ny = y + o.dy;
                                if (nx < left || ny < top || nx >= right || ny >= bottom) continue;
                                const uint8_t v = static_cast<uint8_t>(c * o.weight + 0.5f);
                                uint8_t& d = out[static_cast<size_t>(ny) * width + nx];
                                if (v > d) d = v;
                            }
                        }
                    }
                }
                return out;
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
            uint32_t unused = kInvalidTexture;
            return CreateTextTexture(utf8Text, fontName, pixelSize, bold, align, outWidth, outHeight, 0, unused);
        }

        uint32_t CreateTextTexture(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, float& outWidth, float& outHeight, int outlinePx, uint32_t& outOutlineHandle) {
            outWidth = 0.0f;
            outHeight = 0.0f;
            outOutlineHandle = kInvalidTexture;
            outlinePx = (std::clamp)(outlinePx, 0, 64);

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
            // 縁がテクスチャの端で切れないための余白。測った大きさ(文字送りの枠)より外にはみ出して描かれるフォント
            // (fonts.ttf のような手書き風・太字など)もあるので、文字の大きさの 1/4 ぶん + 縁取りの太さを空けておく
            // (少ないと、はみ出した所や縁取りがテクスチャの端で真っすぐ切れてしまう)
            const int kPadding = TextPadding(pixelSize, outlinePx);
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
                const std::vector<uint8_t> coverage = ReadCoverage(bits, width, height);
                handle = MakeAlphaTexture(coverage, width, height);
                if (handle != kInvalidTexture) {
                    outWidth = static_cast<float>(width);
                    outHeight = static_cast<float>(height);
                    if (outlinePx > 0) {
                        outOutlineHandle = MakeAlphaTexture(
                            DilateCoverage(coverage, width, height, outlinePx, { { 0, 0, width, height } }), width, height);
                    }
                }
                SelectObject(dc, oldBitmap);
            }

            if (bitmap) DeleteObject(bitmap);
            if (oldFont) SelectObject(dc, oldFont);
            if (hFont) DeleteObject(hFont);
            DeleteDC(dc);
            return handle;
        }

        uint32_t CreateTextAtlas(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, std::vector<TextGlyph>& outGlyphs, float& outBlockWidth, float& outBlockHeight) {
            uint32_t unused = kInvalidTexture;
            return CreateTextAtlas(utf8Text, fontName, pixelSize, bold, align, outGlyphs, outBlockWidth, outBlockHeight, 0, unused);
        }

        uint32_t CreateTextAtlas(const std::string& utf8Text, const std::string& fontName, int pixelSize,
            bool bold, int align, std::vector<TextGlyph>& outGlyphs, float& outBlockWidth, float& outBlockHeight,
            int outlinePx, uint32_t& outOutlineHandle, float letterSpacing, float lineSpacing) {
            outOutlineHandle = kInvalidTexture;
            outlinePx = (std::clamp)(outlinePx, 0, 64);
            outGlyphs.clear();
            outBlockWidth = 0.0f;
            outBlockHeight = 0.0f;
            pixelSize = (std::clamp)(pixelSize, 4, 512);

            HDC screen = GetDC(nullptr);
            HDC dc = CreateCompatibleDC(screen);
            ReleaseDC(nullptr, screen);
            if (!dc) return kInvalidTexture;
            HFONT hFont = CreateUIFont(ToWide(fontName), pixelSize, bold);
            HGDIOBJ oldFont = hFont ? SelectObject(dc, hFont) : nullptr;

            TEXTMETRICW metrics{};
            GetTextMetricsW(dc, &metrics);
            const int lineHeight = (std::max)(static_cast<int>(metrics.tmHeight), 1);

            // ---- 行に分けて、各行の文字の位置を測る ----
            struct Line { std::wstring text; std::vector<int> extents; std::vector<Vector4> colors; float width = 0.0f; int characterCount = 0; };
            std::vector<Line> lines(1);
            std::vector<Vector4> colorStack;
            Vector4 currentColor{ 1.0f, 1.0f, 1.0f, 1.0f };
            const std::wstring wideText = ToWide(utf8Text);
            auto parseColorTag = [](const std::wstring& tag, Vector4& outColor) {
                if (tag.size() < 15 || tag.compare(0, 8, L"<color=#") != 0 || tag.back() != L'>') return false;
                const size_t digits = tag.size() - 9;
                if (digits != 6 && digits != 8) return false;
                uint32_t value = 0;
                for (size_t i = 8; i < tag.size() - 1; ++i) {
                    const wchar_t c = tag[i];
                    uint32_t nibble = 0;
                    if (c >= L'0' && c <= L'9') nibble = static_cast<uint32_t>(c - L'0');
                    else if (c >= L'a' && c <= L'f') nibble = static_cast<uint32_t>(c - L'a' + 10);
                    else if (c >= L'A' && c <= L'F') nibble = static_cast<uint32_t>(c - L'A' + 10);
                    else return false;
                    value = (value << 4) | nibble;
                }
                const bool hasAlpha = digits == 8; // #RRGGBBAA
                const float divisor = 255.0f;
                outColor = hasAlpha
                    ? Vector4{ ((value >> 24) & 0xff) / divisor, ((value >> 16) & 0xff) / divisor,
                        ((value >> 8) & 0xff) / divisor, (value & 0xff) / divisor }
                    : Vector4{ ((value >> 16) & 0xff) / divisor, ((value >> 8) & 0xff) / divisor,
                        (value & 0xff) / divisor, 1.0f };
                return true;
            };
            for (size_t i = 0; i < wideText.size();) {
                if (wideText[i] == L'<') {
                    const size_t close = wideText.find(L'>', i + 1);
                    if (close != std::wstring::npos && close - i <= 20) {
                        const std::wstring tag = wideText.substr(i, close - i + 1);
                        Vector4 taggedColor{};
                        if (parseColorTag(tag, taggedColor)) {
                            colorStack.push_back(currentColor);
                            currentColor = taggedColor;
                            i = close + 1;
                            continue;
                        }
                        if (tag == L"</color>") {
                            if (!colorStack.empty()) {
                                currentColor = colorStack.back();
                                colorStack.pop_back();
                            } else {
                                currentColor = { 1.0f, 1.0f, 1.0f, 1.0f };
                            }
                            i = close + 1;
                            continue;
                        }
                    }
                }
                const wchar_t ch = wideText[i++];
                if (ch == L'\r') continue;
                if (ch == L'\n') { lines.emplace_back(); continue; }
                lines.back().text.push_back(ch);
                lines.back().colors.push_back(currentColor);
            }
            float maxLineWidth = 0.0f;
            for (Line& line : lines) {
                if (line.text.empty()) continue;
                // extents[k] = 先頭から k+1 文字ぶんの幅 (文字の並びの位置がそのまま分かる)
                line.extents.resize(line.text.size());
                SIZE size{};
                GetTextExtentExPointW(dc, line.text.c_str(), static_cast<int>(line.text.size()), 0, nullptr, line.extents.data(), &size);
                for (size_t k = 0; k < line.text.size();) {
                    size_t length = 1;
                    if (IS_HIGH_SURROGATE(line.text[k]) && k + 1 < line.text.size() && IS_LOW_SURROGATE(line.text[k + 1])) length = 2;
                    k += length;
                    ++line.characterCount;
                }
                line.width = (std::max)(0.0f, static_cast<float>(size.cx) + (line.characterCount > 1 ? (line.characterCount - 1) * letterSpacing : 0.0f));
                maxLineWidth = (std::max)(maxLineWidth, line.width);
            }

            const int kPadding = TextPadding(pixelSize, outlinePx);    // 枠の余白 (CreateTextTexture と同じ)
            const int margin = TextPadding(pixelSize, outlinePx);      // 文字の周りの余白 (はみ出す部分 + 縁取りが切れないように)
            constexpr int kAtlasMaxWidth = 2048;
            constexpr int kAtlasMaxHeight = 4096;

            // ---- 文字ごとの cell をテクスチャ上に並べる ----
            struct Cell { std::wstring text; int x = 0, y = 0, width = 0; TextGlyph glyph; };
            std::vector<Cell> cells;
            const int cellHeight = lineHeight + margin * 2;
            const float lineAdvance = (std::max)(1.0f, static_cast<float>(lineHeight) + lineSpacing);
            int cursorX = 0, cursorY = 0, atlasWidth = 4;
            int index = 0;
            for (size_t l = 0; l < lines.size(); ++l) {
                const Line& line = lines[l];
                const float alignOffset = (align == 1) ? (maxLineWidth - line.width) * 0.5f : (align == 2 ? maxLineWidth - line.width : 0.0f);
                int characterIndex = 0;
                for (size_t k = 0; k < line.text.size();) {
                    // サロゲートペア (絵文字など) は 2 つで 1 文字
                    size_t length = 1;
                    if (IS_HIGH_SURROGATE(line.text[k]) && k + 1 < line.text.size() && IS_LOW_SURROGATE(line.text[k + 1])) length = 2;
                    const int before = (k == 0) ? 0 : line.extents[k - 1];
                    const int after = line.extents[k + length - 1];
                    const std::wstring ch = line.text.substr(k, length);
                    const Vector4 glyphColor = line.colors[k];
                    const float spacingOffset = characterIndex * letterSpacing;
                    k += length;
                    ++characterIndex;
                    const int thisIndex = index++;
                    if (ch == L" " || ch == L"\t" || ch == L"\u3000") continue;   // 空白は描く物が無い

                    const int cellWidth = (after - before) + margin * 2;
                    if (cursorX > 0 && cursorX + cellWidth > kAtlasMaxWidth) { cursorX = 0; cursorY += cellHeight; }
                    if (cursorY + cellHeight > kAtlasMaxHeight) break;   // 入りきらない分はあきらめる

                    Cell cell;
                    cell.text = ch;
                    cell.x = cursorX;
                    cell.y = cursorY;
                    cell.width = cellWidth;
                    cell.glyph.cellPos = Vector2{ static_cast<float>(cursorX), static_cast<float>(cursorY) };
                    cell.glyph.cellSize = Vector2{ static_cast<float>(cellWidth), static_cast<float>(cellHeight) };
                    cell.glyph.blockPos = Vector2{
                        static_cast<float>(kPadding + alignOffset + before + spacingOffset - margin),
                        static_cast<float>(kPadding + static_cast<float>(l) * lineAdvance - margin) };
                    cell.glyph.color = glyphColor;
                    cell.glyph.index = thisIndex;
                    cells.push_back(cell);
                    cursorX += cellWidth;
                    atlasWidth = (std::max)(atlasWidth, cursorX);
                }
            }
            const int atlasHeight = (std::max)(cursorY + cellHeight, 4);
            outBlockWidth = (std::max)(maxLineWidth + kPadding * 2.0f, 4.0f);
            outBlockHeight = (std::max)((lines.size() > 0 ? (lines.size() - 1) * lineAdvance + lineHeight : 0.0f) + kPadding * 2.0f, 4.0f);

            // ---- 描く ----
            uint32_t handle = kInvalidTexture;
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = atlasWidth;
            info.bmiHeader.biHeight = -atlasHeight;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (bitmap && bits) {
                HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
                std::memset(bits, 0, static_cast<size_t>(atlasWidth) * static_cast<size_t>(atlasHeight) * 4);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(255, 255, 255));
                for (const Cell& cell : cells) {
                    TextOutW(dc, cell.x + margin, cell.y + margin, cell.text.c_str(), static_cast<int>(cell.text.size()));
                }
                GdiFlush();
                const std::vector<uint8_t> coverage = ReadCoverage(bits, atlasWidth, atlasHeight);
                handle = MakeAlphaTexture(coverage, atlasWidth, atlasHeight);
                if (handle != kInvalidTexture) {
                    for (const Cell& cell : cells) outGlyphs.push_back(cell.glyph);
                    if (outlinePx > 0) {
                        // 文字ごとの cell の中だけで太らせる (隣の文字の cell に縁がはみ出さないように)
                        std::vector<Region> regions;
                        for (const Cell& cell : cells) regions.push_back({ cell.x, cell.y, cell.x + cell.width, cell.y + cellHeight });
                        outOutlineHandle = MakeAlphaTexture(
                            DilateCoverage(coverage, atlasWidth, atlasHeight, outlinePx, regions), atlasWidth, atlasHeight);
                    }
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

        uint32_t CreateTextureRGBA(const uint8_t* rgba, int width, int height, const std::string& name) {
            if (!rgba || width <= 0 || height <= 0) return kInvalidTexture;
            DirectX::ScratchImage image;
            if (FAILED(image.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
                static_cast<size_t>(width), static_cast<size_t>(height), 1, 1))) return kInvalidTexture;
            const DirectX::Image* target = image.GetImage(0, 0, 0);
            for (int y = 0; y < height; ++y) {
                std::memcpy(target->pixels + static_cast<size_t>(y) * target->rowPitch,
                    rgba + static_cast<size_t>(y) * static_cast<size_t>(width) * 4, static_cast<size_t>(width) * 4);
            }
            return TextureManager::CreateFromImage(image, "<ui-rgba>" + name + "#" + std::to_string(textTextureSerial++));
        }

        // ============================================================
        // フォント
        // ============================================================
        std::string LoadFontFile(const std::string& path) {
            static std::unordered_map<std::string, std::string> loadedFonts;   // パス → フォント名 (失敗は空)
            if (path.empty()) return std::string();
            const auto it = loadedFonts.find(path);
            if (it != loadedFonts.end()) return it->second;

            std::string family;
            std::error_code ec;
            if (std::filesystem::is_regular_file(path, ec)) {
                // FR_PRIVATE : PC には入れず、このアプリの中だけで使える
                if (AddFontResourceExW(ToWide(path).c_str(), FR_PRIVATE, nullptr) > 0) {
                    std::ifstream file(path, std::ios::binary);
                    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
                    family = ToUtf8(ReadFontFamilyName(bytes));
                }
            }
            loadedFonts[path] = family;   // 失敗も覚えておく (毎フレーム読み直さないように)
            return family;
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

        void RequestSceneChange(const std::string& sceneName, const std::string& transition) {
            SceneManager::GetInstance()->RequestChangeByName(sceneName, transition);
        }

        void RequestSceneRestart(const std::string& transition) {
            SceneManager::GetInstance()->RequestRestartFromGame(transition);
        }

        std::vector<std::string> GetTransitionNames() {
            std::vector<std::string> names{ "None" };
            for (const auto& name : SceneTransition::GetNames()) names.push_back(name);
            return names;
        }

        void RequestQuit() {
            EGGEngine::RequestQuit();
        }

    } // namespace UIPlatform
} // namespace EGGEngine
