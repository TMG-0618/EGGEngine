#include "UIPlatform.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <iterator>
#include <mutex>
#include <set>
#include <unordered_map>

#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "DirectXTex.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/SceneManager/SceneTransition.h"
#include "EGGEngine/DebugLog/DebugLog.h"
#include <externals/nlohmann/json.hpp>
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

            // ============================================================
            // 文字画像 (ビットマップフォント)
            // ============================================================
            std::mutex fontFileMutex;           // LoadFontFile (パッケージ化のスレッドからも呼ぶ)

            struct ActiveBitmapFonts {
                std::shared_ptr<const BitmapFontSet> set;
                std::vector<std::unordered_map<uint32_t, int>> index;  // faces[i] の 文字 → マスの番号
            };
            std::mutex bitmapMutex;
            std::shared_ptr<const ActiveBitmapFonts> activeBitmap;
            bool bitmapManifestTried = false;
            std::atomic<uint32_t> textGeneration{ 1 };
            std::mutex missingMutex;
            std::set<std::string> missingKeys;
            std::vector<MissingGlyph> missingGlyphs;
            constexpr size_t kMaxMissingGlyphs = 500;

            bool IsBlankCodepoint(uint32_t cp) { return cp == 0x20 || cp == 0x09 || cp == 0x3000; }

            std::vector<uint32_t> Utf8ToCodepoints(const std::string& s) {
                std::vector<uint32_t> out;
                for (size_t i = 0; i < s.size();) {
                    const uint8_t c = static_cast<uint8_t>(s[i]);
                    uint32_t cp = 0;
                    int extra = 0;
                    if (c < 0x80) { cp = c; extra = 0; }
                    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
                    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
                    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
                    else { ++i; continue; }
                    bool ok = i + static_cast<size_t>(extra) < s.size();
                    for (int k = 1; ok && k <= extra; ++k) {
                        const uint8_t d = static_cast<uint8_t>(s[i + k]);
                        if ((d & 0xC0) != 0x80) { ok = false; break; }
                        cp = (cp << 6) | (d & 0x3F);
                    }
                    if (!ok) { ++i; continue; }
                    i += static_cast<size_t>(extra) + 1;
                    out.push_back(cp);
                }
                return out;
            }

            std::string CodepointToUtf8(uint32_t cp) {
                std::string out;
                if (cp < 0x80) out.push_back(static_cast<char>(cp));
                else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
                else if (cp < 0x10000) {
                    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                } else {
                    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                return out;
            }

            std::wstring CodepointToWide(uint32_t cp) {
                std::wstring w;
                if (cp >= 0x10000) {
                    cp -= 0x10000;
                    w.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
                    w.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
                } else {
                    w.push_back(static_cast<wchar_t>(cp));
                }
                return w;
            }

            std::string LowerAscii(std::string s) {
                std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return s;
            }
            std::string NormalizeFontPath(std::string p) {
                std::replace(p.begin(), p.end(), '\\', '/');
                while (p.rfind("./", 0) == 0) p.erase(0, 2);
                return LowerAscii(p);
            }

            // 画像ファイルを読んで、α (文字の濃さ) だけを取り出す
            bool LoadAlphaImage(const std::string& utf8Path, int& outWidth, int& outHeight, std::vector<uint8_t>& outAlpha) {
                DirectX::ScratchImage loaded;
                if (FAILED(DirectX::LoadFromWICFile(ToWide(utf8Path).c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, loaded))) return false;
                const DirectX::Image* img = loaded.GetImage(0, 0, 0);
                if (!img) return false;
                DirectX::ScratchImage converted;
                if (img->format != DXGI_FORMAT_R8G8B8A8_UNORM && img->format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) {
                    if (FAILED(DirectX::Convert(*img, DXGI_FORMAT_R8G8B8A8_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, converted))) return false;
                    img = converted.GetImage(0, 0, 0);
                    if (!img) return false;
                }
                outWidth = static_cast<int>(img->width);
                outHeight = static_cast<int>(img->height);
                outAlpha.assign(static_cast<size_t>(outWidth) * static_cast<size_t>(outHeight), 0);
                for (int y = 0; y < outHeight; ++y) {
                    const uint8_t* row = img->pixels + static_cast<size_t>(y) * img->rowPitch;
                    for (int x = 0; x < outWidth; ++x) outAlpha[static_cast<size_t>(y) * outWidth + x] = row[x * 4 + 3];
                }
                return true;
            }

            // 「白 + α」の PNG を書く
            bool SaveAlphaPng(const uint8_t* alpha, int width, int height, int stride, const std::filesystem::path& path) {
                DirectX::ScratchImage image;
                if (FAILED(image.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM, static_cast<size_t>(width), static_cast<size_t>(height), 1, 1))) return false;
                const DirectX::Image* target = image.GetImage(0, 0, 0);
                for (int y = 0; y < height; ++y) {
                    const uint8_t* src = alpha + static_cast<size_t>(y) * static_cast<size_t>(stride);
                    uint8_t* dst = target->pixels + static_cast<size_t>(y) * target->rowPitch;
                    for (int x = 0; x < width; ++x, dst += 4) { dst[0] = 255; dst[1] = 255; dst[2] = 255; dst[3] = src[x]; }
                }
                return SUCCEEDED(DirectX::SaveToWICFile(*target, DirectX::WIC_FLAGS_NONE,
                    DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), path.wstring().c_str()));
            }

            std::shared_ptr<const ActiveBitmapFonts> MakeActive(std::shared_ptr<const BitmapFontSet> set) {
                if (!set || set->faces.empty()) return nullptr;
                auto active = std::make_shared<ActiveBitmapFonts>();
                active->set = set;
                for (const BitmapFontFace& face : set->faces) {
                    std::unordered_map<uint32_t, int> map;
                    for (size_t i = 0; i < face.codepoints.size(); ++i) map.emplace(face.codepoints[i], static_cast<int>(i));
                    active->index.push_back(std::move(map));
                }
                return active;
            }

            // 書き出したゲーム : resources/FontAtlas/fonts.json と画像を読む
            std::shared_ptr<const BitmapFontSet> LoadBitmapFontManifest() {
                std::error_code ec;
                if (!std::filesystem::is_regular_file(kBitmapFontManifest, ec)) return nullptr;
                std::ifstream file(kBitmapFontManifest, std::ios::binary);
                const nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
                if (!j.is_object()) { DebugLog::Warning("[文字画像] {} を読めませんでした", kBitmapFontManifest); return nullptr; }
                auto set = std::make_shared<BitmapFontSet>();
                if (const auto it = j.find("fontFiles"); it != j.end() && it->is_object()) {
                    for (auto f = it->begin(); f != it->end(); ++f) if (f.value().is_string()) set->fontFiles[f.key()] = f.value().get<std::string>();
                }
                const auto faces = j.find("faces");
                if (faces == j.end() || !faces->is_array()) return nullptr;
                for (const auto& f : *faces) {
                    if (!f.is_object()) continue;
                    BitmapFontFace face;
                    face.font = f.value("font", std::string());
                    face.pixelSize = f.value("size", 0);
                    face.bold = f.value("bold", false);
                    face.lineHeight = f.value("lineHeight", 0);
                    face.margin = f.value("margin", 0);
                    face.cellWidth = f.value("cellWidth", 0);
                    face.cellHeight = f.value("cellHeight", 0);
                    face.columns = (std::max)(1, f.value("columns", 1));
                    face.codepoints = Utf8ToCodepoints(f.value("chars", std::string()));
                    if (const auto a = f.find("advances"); a != f.end() && a->is_array()) for (const auto& v : *a) face.advances.push_back(v.is_number() ? v.get<int>() : 0);
                    face.advances.resize(face.codepoints.size(), face.pixelSize / 2);
                    if (face.pixelSize <= 0 || face.cellWidth <= 0 || face.cellHeight <= 0 || face.codepoints.empty()) continue;
                    const int rows = static_cast<int>((face.codepoints.size() + face.columns - 1) / face.columns);
                    face.imageWidth = face.columns * face.cellWidth;
                    face.imageHeight = rows * face.cellHeight;
                    face.coverage.assign(static_cast<size_t>(face.imageWidth) * static_cast<size_t>(face.imageHeight), 0);
                    bool loaded = false;
                    // まとめた 1 枚があればそれを、無ければ 1 文字 1 枚の画像を並べる
                    if (const std::string image = f.value("image", std::string()); !image.empty()) {
                        int w = 0, h = 0;
                        std::vector<uint8_t> alpha;
                        if (LoadAlphaImage(image, w, h, alpha)) {
                            for (int y = 0; y < (std::min)(h, face.imageHeight); ++y)
                                std::memcpy(face.coverage.data() + static_cast<size_t>(y) * face.imageWidth, alpha.data() + static_cast<size_t>(y) * w,
                                    static_cast<size_t>((std::min)(w, face.imageWidth)));
                            loaded = true;
                        } else {
                            DebugLog::Warning("[文字画像] 画像を読めませんでした : {}", image);
                        }
                    }
                    if (!loaded) {
                        if (const std::string dir = f.value("glyphDir", std::string()); !dir.empty()) {
                            int count = 0;
                            for (size_t i = 0; i < face.codepoints.size(); ++i) {
                                if (IsBlankCodepoint(face.codepoints[i])) continue;
                                char name[32];
                                std::snprintf(name, sizeof(name), "/U+%04X.png", face.codepoints[i]);
                                int w = 0, h = 0;
                                std::vector<uint8_t> alpha;
                                if (!LoadAlphaImage(dir + name, w, h, alpha)) continue;
                                const int cx = static_cast<int>(i % face.columns) * face.cellWidth, cy = static_cast<int>(i / face.columns) * face.cellHeight;
                                for (int y = 0; y < (std::min)(h, face.cellHeight); ++y)
                                    std::memcpy(face.coverage.data() + static_cast<size_t>(cy + y) * face.imageWidth + cx, alpha.data() + static_cast<size_t>(y) * w,
                                        static_cast<size_t>((std::min)(w, face.cellWidth)));
                                ++count;
                            }
                            loaded = count > 0;
                        }
                    }
                    if (!loaded) { DebugLog::Warning("[文字画像] {} {}px の画像がありません", face.font, face.pixelSize); continue; }
                    set->faces.push_back(std::move(face));
                }
                if (set->faces.empty()) return nullptr;
                DebugLog::Log("[文字画像] {} 種類のフォントを文字画像で描きます", set->faces.size());
                return set;
            }

            std::shared_ptr<const ActiveBitmapFonts> CurrentBitmapFonts() {
                std::lock_guard<std::mutex> lock(bitmapMutex);
#ifndef EGG_EDITOR
                if (!bitmapManifestTried) {
                    bitmapManifestTried = true;
                    activeBitmap = MakeActive(LoadBitmapFontManifest());
                    if (activeBitmap) textGeneration++;
                }
#endif
                return activeBitmap;
            }

            void RecordMissing(uint32_t cp, const BitmapFontFace& face, int pixelSize, const std::string& text) {
                std::lock_guard<std::mutex> lock(missingMutex);
                const std::string key = face.font + "|" + std::to_string(pixelSize) + "|" + std::to_string(cp);
                if (!missingKeys.insert(key).second) return;
                if (missingGlyphs.size() >= kMaxMissingGlyphs) return;
                MissingGlyph m;
                m.codepoint = cp;
                m.font = face.font;
                m.pixelSize = pixelSize;
                m.text = text.size() > 120 ? text.substr(0, 120) + "..." : text;
                missingGlyphs.push_back(m);
                DebugLog::Warning("[文字画像] 「{}」(U+{:04X}) が文字画像にありません (フォント {} {}px / 文字列「{}」)",
                    CodepointToUtf8(cp), cp, face.font, pixelSize, m.text);
            }

            // fontName / pixelSize / bold に一番近い文字画像。scale = 描く大きさ / 画像の大きさ
            struct FaceChoice { const BitmapFontFace* face = nullptr; const std::unordered_map<uint32_t, int>* index = nullptr; float scale = 1.0f; };
            FaceChoice ChooseFace(const ActiveBitmapFonts& active, const std::string& fontName, int pixelSize, bool bold) {
                const auto& faces = active.set->faces;
                const std::string want = LowerAscii(fontName);
                int best = -1, bestScore = 0x7fffffff;
                for (size_t i = 0; i < faces.size(); ++i) {
                    const BitmapFontFace& f = faces[i];
                    // フォント名 > 太字 > 大きさの近さ (同じ近さなら大きい方 = 縮めて使う方がきれい)
                    int score = std::abs(f.pixelSize - pixelSize) * 2 + (f.pixelSize < pixelSize ? 1 : 0);
                    if (LowerAscii(f.font) != want) score += 1000000;
                    if (f.bold != bold) score += 100000;
                    if (score < bestScore) { bestScore = score; best = static_cast<int>(i); }
                }
                FaceChoice choice;
                if (best < 0) return choice;
                choice.face = &faces[best];
                choice.index = &active.index[best];
                choice.scale = static_cast<float>(pixelSize) / static_cast<float>((std::max)(choice.face->pixelSize, 1));
                if (bestScore != 0) {
                    std::lock_guard<std::mutex> lock(missingMutex);
                    const std::string key = "face|" + fontName + "|" + std::to_string(pixelSize) + "|" + (bold ? "b" : "n");
                    if (missingKeys.insert(key).second) {
                        DebugLog::Warning("[文字画像] {} {}px{} の文字画像がないので、{} {}px{} で代わりに描きます{}", fontName, pixelSize, bold ? " (太字)" : "",
                            choice.face->font, choice.face->pixelSize, choice.face->bold ? " (太字)" : "", choice.scale == 1.0f ? "" : " (拡大縮小)");
                    }
                }
                return choice;
            }

            // 1 文字ぶん : glyph = マスの番号 / -1 = 画像に無い (□ を描く) / -2 = 空白 (描く物が無い)
            struct BitmapGlyph { int glyph = -2; float advance = 0.0f; };
            BitmapGlyph ResolveGlyph(const FaceChoice& c, uint32_t cp, int pixelSize, const std::string& text) {
                BitmapGlyph g;
                const uint32_t look = cp == 0x09 ? 0x20 : cp;
                if (const auto it = c.index->find(look); it != c.index->end()) {
                    g.advance = static_cast<float>(c.face->advances[it->second]) * c.scale;
                    g.glyph = IsBlankCodepoint(cp) ? -2 : it->second;
                    return g;
                }
                if (IsBlankCodepoint(cp)) { g.glyph = -2; g.advance = cp == 0x3000 ? static_cast<float>(pixelSize) : pixelSize * 0.3f; return g; }
                RecordMissing(cp, *c.face, pixelSize, text);
                g.glyph = -1;
                g.advance = pixelSize * 0.6f;
                return g;
            }

            // dst の (ox, oy) を左上にして、1 文字のマスを描く (濃い方を残す)。scale で拡大縮小 (線形補間)
            void BlitGlyph(std::vector<uint8_t>& dst, int dw, int dh, int ox, int oy, const FaceChoice& c, const BitmapGlyph& g) {
                const BitmapFontFace& f = *c.face;
                const float s = c.scale;
                const int cw = (std::max)(1, static_cast<int>(std::ceil(f.cellWidth * s)));
                const int ch = (std::max)(1, static_cast<int>(std::ceil(f.cellHeight * s)));
                auto put = [&](int x, int y, uint8_t v) {
                    const int px = ox + x, py = oy + y;
                    if (px < 0 || py < 0 || px >= dw || py >= dh || v == 0) return;
                    uint8_t& d = dst[static_cast<size_t>(py) * dw + px];
                    if (v > d) d = v;
                };
                if (g.glyph == -1) {
                    // 画像に無い文字 : □
                    const int m = static_cast<int>(std::lround(f.margin * s));
                    const int line = (std::max)(1, static_cast<int>(std::lround(f.lineHeight * s)));
                    const int left = m + 1, right = m + (std::max)(3, static_cast<int>(g.advance) - 2);
                    const int top = m + line / 8, bottom = m + line - line / 8;
                    const int t = (std::max)(1, static_cast<int>(std::lround(f.pixelSize * s / 16.0f)));
                    for (int y = top; y < bottom; ++y)
                        for (int x = left; x < right; ++x)
                            if (x < left + t || x >= right - t || y < top + t || y >= bottom - t) put(x, y, 255);
                    return;
                }
                if (g.glyph < 0) return;
                const int sx = static_cast<int>(g.glyph % f.columns) * f.cellWidth, sy = static_cast<int>(g.glyph / f.columns) * f.cellHeight;
                auto src = [&](int x, int y) -> float {
                    x = (std::clamp)(x, 0, f.cellWidth - 1);
                    y = (std::clamp)(y, 0, f.cellHeight - 1);
                    return f.coverage[static_cast<size_t>(sy + y) * f.imageWidth + sx + x];
                };
                if (std::fabs(s - 1.0f) < 0.001f) {
                    for (int y = 0; y < f.cellHeight; ++y)
                        for (int x = 0; x < f.cellWidth; ++x) put(x, y, static_cast<uint8_t>(src(x, y)));
                    return;
                }
                for (int y = 0; y < ch; ++y) {
                    const float v = (y + 0.5f) / s - 0.5f;
                    const int y0 = static_cast<int>(std::floor(v));
                    const float fy = v - y0;
                    for (int x = 0; x < cw; ++x) {
                        const float u = (x + 0.5f) / s - 0.5f;
                        const int x0 = static_cast<int>(std::floor(u));
                        const float fx = u - x0;
                        const float top = src(x0, y0) * (1.0f - fx) + src(x0 + 1, y0) * fx;
                        const float bottom = src(x0, y0 + 1) * (1.0f - fx) + src(x0 + 1, y0 + 1) * fx;
                        put(x, y, static_cast<uint8_t>((std::clamp)(top * (1.0f - fy) + bottom * fy + 0.5f, 0.0f, 255.0f)));
                    }
                }
            }

            // 文字画像で CreateTextTexture と同じ物を作る
            uint32_t BitmapTextTexture(const ActiveBitmapFonts& active, const std::string& utf8Text, const std::string& fontName, int pixelSize,
                bool bold, int align, float& outWidth, float& outHeight, int outlinePx, uint32_t& outOutlineHandle) {
                const FaceChoice c = ChooseFace(active, fontName, pixelSize, bold);
                if (!c.face) return kInvalidTexture;
                struct Line { std::vector<BitmapGlyph> glyphs; float width = 0.0f; };
                std::vector<Line> lines(1);
                std::vector<uint32_t> cps = Utf8ToCodepoints(utf8Text);
                if (cps.empty()) cps.push_back(0x20);
                for (uint32_t cp : cps) {
                    if (cp == '\r') continue;
                    if (cp == '\n') { lines.emplace_back(); continue; }
                    const BitmapGlyph g = ResolveGlyph(c, cp, pixelSize, utf8Text);
                    lines.back().glyphs.push_back(g);
                    lines.back().width += g.advance;
                }
                float maxWidth = 0.0f;
                for (const Line& l : lines) maxWidth = (std::max)(maxWidth, l.width);
                const float lineHeight = c.face->lineHeight * c.scale;
                const float marginS = c.face->margin * c.scale;
                const int pad = TextPadding(pixelSize, outlinePx);
                const int width = (std::clamp)(static_cast<int>(std::ceil(maxWidth)) + pad * 2, 4, 4096);
                const int height = (std::clamp)(static_cast<int>(std::ceil(lineHeight * lines.size())) + pad * 2, 4, 4096);
                std::vector<uint8_t> coverage(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
                for (size_t l = 0; l < lines.size(); ++l) {
                    const Line& line = lines[l];
                    float x = (align == 1) ? (maxWidth - line.width) * 0.5f : (align == 2 ? maxWidth - line.width : 0.0f);
                    for (const BitmapGlyph& g : line.glyphs) {
                        BlitGlyph(coverage, width, height, static_cast<int>(std::lround(pad + x - marginS)),
                            static_cast<int>(std::lround(pad + l * lineHeight - marginS)), c, g);
                        x += g.advance;
                    }
                }
                const uint32_t handle = MakeAlphaTexture(coverage, width, height);
                if (handle != kInvalidTexture) {
                    outWidth = static_cast<float>(width);
                    outHeight = static_cast<float>(height);
                    if (outlinePx > 0) outOutlineHandle = MakeAlphaTexture(DilateCoverage(coverage, width, height, outlinePx, { { 0, 0, width, height } }), width, height);
                }
                return handle;
            }

            // 文字画像で CreateTextAtlas と同じ物を作る (<color=#...> も同じように読む)
            uint32_t BitmapTextAtlas(const ActiveBitmapFonts& active, const std::string& utf8Text, const std::string& fontName, int pixelSize,
                bool bold, int align, std::vector<TextGlyph>& outGlyphs, float& outBlockWidth, float& outBlockHeight,
                int outlinePx, uint32_t& outOutlineHandle, float letterSpacing, float lineSpacing) {
                const FaceChoice c = ChooseFace(active, fontName, pixelSize, bold);
                if (!c.face) return kInvalidTexture;
                struct Item { BitmapGlyph g; Vector4 color; };
                struct Line { std::vector<Item> items; float width = 0.0f; };
                std::vector<Line> lines(1);
                const std::vector<uint32_t> cps = Utf8ToCodepoints(utf8Text);
                std::vector<Vector4> colorStack;
                Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
                for (size_t i = 0; i < cps.size();) {
                    if (cps[i] == '<') {
                        // <color=#RRGGBB> / <color=#RRGGBBAA> / </color>
                        size_t close = i + 1;
                        while (close < cps.size() && close - i <= 20 && cps[close] != '>') ++close;
                        if (close < cps.size() && cps[close] == '>') {
                            std::string tag;
                            for (size_t k = i; k <= close; ++k) tag += cps[k] < 0x80 ? static_cast<char>(cps[k]) : '?';
                            if (tag == "</color>") {
                                if (!colorStack.empty()) { color = colorStack.back(); colorStack.pop_back(); } else color = { 1.0f, 1.0f, 1.0f, 1.0f };
                                i = close + 1;
                                continue;
                            }
                            const size_t digits = tag.size() >= 9 ? tag.size() - 9 : 0;
                            if (tag.rfind("<color=#", 0) == 0 && (digits == 6 || digits == 8) &&
                                tag.find_first_not_of("0123456789abcdefABCDEF", 8) == tag.size() - 1) {
                                const uint32_t v = static_cast<uint32_t>(std::stoul(tag.substr(8, digits), nullptr, 16));
                                colorStack.push_back(color);
                                color = digits == 8
                                    ? Vector4{ ((v >> 24) & 0xff) / 255.0f, ((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, (v & 0xff) / 255.0f }
                                    : Vector4{ ((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, (v & 0xff) / 255.0f, 1.0f };
                                i = close + 1;
                                continue;
                            }
                        }
                    }
                    const uint32_t cp = cps[i++];
                    if (cp == '\r') continue;
                    if (cp == '\n') { lines.emplace_back(); continue; }
                    Item item{ ResolveGlyph(c, cp, pixelSize, utf8Text), color };
                    lines.back().items.push_back(item);
                }
                float maxWidth = 0.0f;
                for (Line& l : lines) {
                    for (const Item& item : l.items) l.width += item.g.advance;
                    if (l.items.size() > 1) l.width += (l.items.size() - 1) * letterSpacing;
                    l.width = (std::max)(0.0f, l.width);
                    maxWidth = (std::max)(maxWidth, l.width);
                }
                const float lineHeight = c.face->lineHeight * c.scale;
                const float lineAdvance = (std::max)(1.0f, lineHeight + lineSpacing);
                const int pad = TextPadding(pixelSize, outlinePx);
                const int marginS = static_cast<int>(std::lround(c.face->margin * c.scale));
                const int m = marginS + outlinePx;
                const int cw = (std::max)(1, static_cast<int>(std::ceil(c.face->cellWidth * c.scale))) + outlinePx * 2;
                const int ch = (std::max)(1, static_cast<int>(std::ceil(c.face->cellHeight * c.scale))) + outlinePx * 2;
                constexpr int kAtlasMaxWidth = 2048;
                constexpr int kAtlasMaxHeight = 4096;

                struct Cell { int x, y; BitmapGlyph g; TextGlyph glyph; };
                std::vector<Cell> cells;
                int cursorX = 0, cursorY = 0, atlasWidth = 4, index = 0;
                for (size_t l = 0; l < lines.size(); ++l) {
                    const Line& line = lines[l];
                    const float alignOffset = (align == 1) ? (maxWidth - line.width) * 0.5f : (align == 2 ? maxWidth - line.width : 0.0f);
                    float before = 0.0f;
                    for (size_t k = 0; k < line.items.size(); ++k) {
                        const Item& item = line.items[k];
                        const float x = before + k * letterSpacing;
                        before += item.g.advance;
                        const int thisIndex = index++;
                        if (item.g.glyph == -2) continue;   // 空白は描く物が無い
                        if (cursorX > 0 && cursorX + cw > kAtlasMaxWidth) { cursorX = 0; cursorY += ch; }
                        if (cursorY + ch > kAtlasMaxHeight) break;
                        Cell cell{ cursorX, cursorY, item.g, {} };
                        cell.glyph.cellPos = Vector2{ static_cast<float>(cursorX), static_cast<float>(cursorY) };
                        cell.glyph.cellSize = Vector2{ static_cast<float>(cw), static_cast<float>(ch) };
                        cell.glyph.blockPos = Vector2{ pad + alignOffset + x - m, pad + l * lineAdvance - m };
                        cell.glyph.color = item.color;
                        cell.glyph.index = thisIndex;
                        cells.push_back(cell);
                        cursorX += cw;
                        atlasWidth = (std::max)(atlasWidth, cursorX);
                    }
                }
                const int atlasHeight = (std::max)(cursorY + ch, 4);
                outBlockWidth = (std::max)(maxWidth + pad * 2.0f, 4.0f);
                outBlockHeight = (std::max)((lines.size() - 1) * lineAdvance + lineHeight + pad * 2.0f, 4.0f);
                std::vector<uint8_t> coverage(static_cast<size_t>(atlasWidth) * static_cast<size_t>(atlasHeight), 0);
                for (const Cell& cell : cells) BlitGlyph(coverage, atlasWidth, atlasHeight, cell.x + outlinePx, cell.y + outlinePx, c, cell.g);
                const uint32_t handle = MakeAlphaTexture(coverage, atlasWidth, atlasHeight);
                if (handle != kInvalidTexture) {
                    for (const Cell& cell : cells) outGlyphs.push_back(cell.glyph);
                    if (outlinePx > 0) {
                        std::vector<Region> regions;
                        for (const Cell& cell : cells) regions.push_back({ cell.x, cell.y, cell.x + cw, cell.y + ch });
                        outOutlineHandle = MakeAlphaTexture(DilateCoverage(coverage, atlasWidth, atlasHeight, outlinePx, regions), atlasWidth, atlasHeight);
                    }
                }
                return handle;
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
            // 文字画像で描く (フォントを使わない)
            if (const auto bitmap = CurrentBitmapFonts()) {
                return BitmapTextTexture(*bitmap, utf8Text, fontName, (std::clamp)(pixelSize, 4, 512), bold, align,
                    outWidth, outHeight, outlinePx, outOutlineHandle);
            }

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
            // 文字画像で描く (フォントを使わない)
            if (const auto bitmap = CurrentBitmapFonts()) {
                return BitmapTextAtlas(*bitmap, utf8Text, fontName, pixelSize, bold, align, outGlyphs, outBlockWidth, outBlockHeight,
                    outlinePx, outOutlineHandle, letterSpacing, lineSpacing);
            }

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
            std::lock_guard<std::mutex> lock(fontFileMutex);     // パッケージ化のスレッドからも呼ぶ
            const auto it = loadedFonts.find(path);
            if (it != loadedFonts.end()) return it->second;

            std::string family;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec)) {
                // 書き出したゲーム (文字画像で描く) : フォントファイルは無いので、文字画像を作ったときのフォント名を使う
                if (const auto bitmap = CurrentBitmapFonts()) {
                    const std::string want = NormalizeFontPath(path);
                    for (const auto& [file, name] : bitmap->set->fontFiles) {
                        if (NormalizeFontPath(file) == want) { family = name; break; }
                    }
                }
            } else {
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
        // 文字画像
        // ============================================================
        bool BakeBitmapFontFace(const std::string& fontName, int pixelSize, bool bold, const std::vector<uint32_t>& codepoints,
            BitmapFontFace& out, std::string& error) {
            out = BitmapFontFace{};
            pixelSize = (std::clamp)(pixelSize, 4, 512);
            out.font = fontName;
            out.pixelSize = pixelSize;
            out.bold = bold;
            if (codepoints.empty()) { error = "文字がありません"; return false; }

            HDC screen = GetDC(nullptr);
            HDC dc = CreateCompatibleDC(screen);
            ReleaseDC(nullptr, screen);
            if (!dc) { error = "GDI の準備に失敗しました"; return false; }
            HFONT hFont = CreateUIFont(ToWide(fontName), pixelSize, bold);
            HGDIOBJ oldFont = hFont ? SelectObject(dc, hFont) : nullptr;
            TEXTMETRICW metrics{};
            GetTextMetricsW(dc, &metrics);
            out.lineHeight = (std::max)(static_cast<int>(metrics.tmHeight), 1);
            out.margin = TextPadding(pixelSize, 0);

            // 文字送りを測る (マスの幅 = 一番広い文字 + 余白。全部の文字で同じ)
            int maxAdvance = 1;
            for (uint32_t cp : codepoints) {
                const std::wstring w = CodepointToWide(cp);
                SIZE size{};
                GetTextExtentPoint32W(dc, w.c_str(), static_cast<int>(w.size()), &size);
                out.codepoints.push_back(cp);
                out.advances.push_back(static_cast<int>(size.cx));
                maxAdvance = (std::max)(maxAdvance, static_cast<int>(size.cx));
                if (cp <= 0xFFFF && !IsBlankCodepoint(cp)) {
                    WORD glyph = 0;
                    if (GetGlyphIndicesW(dc, w.c_str(), 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR || glyph == 0xFFFF) out.notInFont.push_back(cp);
                }
            }
            out.cellWidth = maxAdvance + out.margin * 2;
            out.cellHeight = out.lineHeight + out.margin * 2;
            const size_t n = out.codepoints.size();
            // なるべく正方形に並べる
            out.columns = (std::max)(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n) * out.cellHeight / out.cellWidth))));
            const int rows = static_cast<int>((n + out.columns - 1) / out.columns);
            out.imageWidth = out.columns * out.cellWidth;
            out.imageHeight = rows * out.cellHeight;

            bool ok = false;
            if (out.imageWidth > 16384 || out.imageHeight > 16384) {
                error = "画像が大きすぎます (" + std::to_string(out.imageWidth) + " x " + std::to_string(out.imageHeight) + ")。文字を減らすか、文字を小さくしてください";
            } else {
                BITMAPINFO info{};
                info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                info.bmiHeader.biWidth = out.imageWidth;
                info.bmiHeader.biHeight = -out.imageHeight;
                info.bmiHeader.biPlanes = 1;
                info.bmiHeader.biBitCount = 32;
                info.bmiHeader.biCompression = BI_RGB;
                void* bits = nullptr;
                HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
                if (bitmap && bits) {
                    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
                    std::memset(bits, 0, static_cast<size_t>(out.imageWidth) * static_cast<size_t>(out.imageHeight) * 4);
                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, RGB(255, 255, 255));
                    for (size_t i = 0; i < n; ++i) {
                        if (IsBlankCodepoint(out.codepoints[i])) continue;
                        const std::wstring w = CodepointToWide(out.codepoints[i]);
                        const int x = static_cast<int>(i % out.columns) * out.cellWidth + out.margin;
                        const int y = static_cast<int>(i / out.columns) * out.cellHeight + out.margin;
                        TextOutW(dc, x, y, w.c_str(), static_cast<int>(w.size()));
                    }
                    GdiFlush();
                    out.coverage = ReadCoverage(bits, out.imageWidth, out.imageHeight);
                    SelectObject(dc, oldBitmap);
                    ok = true;
                } else {
                    error = "画像を用意できませんでした";
                }
                if (bitmap) DeleteObject(bitmap);
            }
            if (oldFont) SelectObject(dc, oldFont);
            if (hFont) DeleteObject(hFont);
            DeleteDC(dc);
            return ok;
        }

        bool SaveBitmapFontSet(const BitmapFontSet& set, const std::string& gameRootUtf8, int layout,
            std::vector<std::string>& writtenFiles, std::string& error) {
            namespace fs = std::filesystem;
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);     // PNG を書く (WIC) のに要る
            struct ComScope { bool on; ~ComScope() { if (on) CoUninitialize(); } } comScope{ SUCCEEDED(com) };
            const fs::path root(ToWide(gameRootUtf8));
            const fs::path folder = root / ToWide(kBitmapFontFolder);
            std::error_code ec;
            fs::create_directories(folder, ec);
            if (ec) { error = "フォルダを作れませんでした : " + ec.message(); return false; }
            const std::string relFolder = kBitmapFontFolder;
            nlohmann::json manifest;
            manifest["version"] = 1;
            nlohmann::json files = nlohmann::json::object();
            for (const auto& [file, name] : set.fontFiles) files[file] = name;
            manifest["fontFiles"] = files;
            nlohmann::json faces = nlohmann::json::array();
            for (size_t i = 0; i < set.faces.size(); ++i) {
                const BitmapFontFace& face = set.faces[i];
                // ファイル名 : Face00_Yu_Gothic_UI_20_B (英数字以外は _ 。日本語のフォント名でもぶつからないよう番号を付ける)
                std::string safe;
                for (char ch : face.font) {
                    const bool alnum = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
                    if (alnum) safe.push_back(ch);
                    else if (!safe.empty() && safe.back() != '_') safe.push_back('_');
                }
                while (!safe.empty() && safe.back() == '_') safe.pop_back();
                char prefix[16];
                std::snprintf(prefix, sizeof(prefix), "Face%02d", static_cast<int>(i));
                const std::string base = std::string(prefix) + (safe.empty() ? "" : "_" + safe) + "_" + std::to_string(face.pixelSize) + (face.bold ? "_B" : "");
                nlohmann::json j;
                j["font"] = face.font;
                j["size"] = face.pixelSize;
                j["bold"] = face.bold;
                j["lineHeight"] = face.lineHeight;
                j["margin"] = face.margin;
                j["cellWidth"] = face.cellWidth;
                j["cellHeight"] = face.cellHeight;
                j["columns"] = face.columns;
                std::string chars;
                for (uint32_t cp : face.codepoints) chars += CodepointToUtf8(cp);
                j["chars"] = chars;
                j["advances"] = face.advances;
                if (layout == 0 || layout == 2) {
                    const fs::path file = folder / (base + ".png");
                    if (!SaveAlphaPng(face.coverage.data(), face.imageWidth, face.imageHeight, face.imageWidth, file)) {
                        error = "画像を書けませんでした : " + base + ".png";
                        return false;
                    }
                    j["image"] = relFolder + "/" + base + ".png";
                    writtenFiles.push_back(relFolder + "/" + base + ".png");
                }
                if (layout == 1 || layout == 2) {
                    const fs::path dir = folder / base;
                    fs::create_directories(dir, ec);
                    for (size_t g = 0; g < face.codepoints.size(); ++g) {
                        if (IsBlankCodepoint(face.codepoints[g])) continue;
                        char name[32];
                        std::snprintf(name, sizeof(name), "U+%04X.png", face.codepoints[g]);
                        const int x = static_cast<int>(g % face.columns) * face.cellWidth, y = static_cast<int>(g / face.columns) * face.cellHeight;
                        const uint8_t* start = face.coverage.data() + static_cast<size_t>(y) * face.imageWidth + x;
                        if (!SaveAlphaPng(start, face.cellWidth, face.cellHeight, face.imageWidth, dir / name)) {
                            error = std::string("画像を書けませんでした : ") + base + "/" + name;
                            return false;
                        }
                        writtenFiles.push_back(relFolder + "/" + base + "/" + name);
                    }
                    j["glyphDir"] = relFolder + "/" + base;
                }
                faces.push_back(j);
            }
            manifest["faces"] = faces;
            std::ofstream out(root / ToWide(kBitmapFontManifest), std::ios::binary);
            if (!out) { error = "fonts.json を書けませんでした"; return false; }
            out << manifest.dump(1);
            writtenFiles.push_back(kBitmapFontManifest);
            return true;
        }

        void SetBitmapFontSet(std::shared_ptr<const BitmapFontSet> set) {
            {
                std::lock_guard<std::mutex> lock(bitmapMutex);
                bitmapManifestTried = true;
                activeBitmap = MakeActive(std::move(set));
            }
            textGeneration++;
        }

        bool IsBitmapFontActive() { return CurrentBitmapFonts() != nullptr; }

        uint32_t GetTextGeneration() {
            CurrentBitmapFonts();       // 書き出したゲームは、ここで fonts.json を読む (読めたら番号が変わる)
            return textGeneration.load();
        }

        std::vector<MissingGlyph> GetMissingGlyphs() {
            std::lock_guard<std::mutex> lock(missingMutex);
            return missingGlyphs;
        }

        void ClearMissingGlyphs() {
            std::lock_guard<std::mutex> lock(missingMutex);
            missingGlyphs.clear();
            missingKeys.clear();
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
