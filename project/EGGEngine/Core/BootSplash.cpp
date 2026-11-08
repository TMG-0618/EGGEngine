#include "EGGEngine/Core/BootSplash.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <externals/nlohmann/json.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/Core/EggIntroAnimation.h"
#include "EGGEngine/Core/BootSplashLogo.h"
#include "EGGEngine/WindowApp/WindowApp.h"

namespace EGGEngine {
namespace BootSplash {

    namespace {
        constexpr int kWindowWidth = 640;
        constexpr int kWindowHeight = 360;
        constexpr int kStageCount = static_cast<int>(Stage::Count);
        constexpr const char* kStatsPath = "Library/BootStats.json";
        constexpr UINT_PTR kTimerId = 1;

        double Now() {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        std::wstring Widen(const std::string& text) {
            if (text.empty()) return std::wstring();
            const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>(length), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), length);
            return out;
        }

        // ---- 状態 (メインのスレッドが書き、起動画面のスレッドが読む) ----
        struct State {
            std::mutex mutex;
            std::wstring text = L"起動中…";
            std::wstring detail;
            int stage = 0;
            int stageTicks = 0;
            int ticks[kStageCount] = {};            // 段階ごとの、進んだ数
            int expected[kStageCount] = {};         // 前に起動したときの数 (0 = 分からない)
            bool complete = false;
            bool preview = false;
        };
        State gState;
        std::atomic<bool> gActive{ false };
        std::atomic<bool> gClosed{ false };
        std::thread gThread;
        HWND gWindow = nullptr;

        // 設定 (起動画面のスレッドで使うので、始める前に写しておく)
        struct Look {
            std::wstring logo;
            float background[4];
            float accent[4];
            float completeHold;
        };
        Look gLook;

        float TargetProgress() {
            // 段階ごとに同じ幅。段階の中は、前の記録があればその割合、無ければだんだん近づく
            std::lock_guard<std::mutex> lock(gState.mutex);
            if (gState.complete) return 1.0f;
            const int expected = gState.expected[gState.stage];
            const int ticks = gState.ticks[gState.stage];
            float inside = expected > 0 ? (std::min)(static_cast<float>(ticks) / expected, 1.0f)
                                        : 1.0f - std::exp(-static_cast<float>(ticks) / 6.0f);
            inside = (std::min)(inside, 0.97f);
            return (gState.stage + inside) / kStageCount;
        }

        void LoadStats() {
            std::ifstream file(kStatsPath);
            if (!file.is_open()) return;
            const nlohmann::json root = nlohmann::json::parse(file, nullptr, false);
            if (!root.is_object()) return;
            const auto it = root.find("stageTicks");
            if (it == root.end() || !it->is_array()) return;
            for (int i = 0; i < kStageCount && i < static_cast<int>(it->size()); ++i) {
                if ((*it)[i].is_number_integer()) gState.expected[i] = (*it)[i].get<int>();
            }
        }

        void SaveStats() {
            nlohmann::json root;
            nlohmann::json ticks = nlohmann::json::array();
            for (int i = 0; i < kStageCount; ++i) ticks.push_back(gState.ticks[i]);
            root["stageTicks"] = ticks;
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(kStatsPath).parent_path(), ec);
            std::ofstream file(kStatsPath);
            if (file.is_open()) file << root.dump(2);
        }

        Gdiplus::Color ToColor(const float c[4], float alpha = 1.0f) {
            auto b = [](float v) { return static_cast<BYTE>((std::clamp)(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
            return Gdiplus::Color(b(c[3] * alpha), b(c[0]), b(c[1]), b(c[2]));
        }

        // ---- 起動画面のウィンドウ (専用のスレッド) ----
        struct Painter {
            std::unique_ptr<Gdiplus::Image> logo;
            std::unique_ptr<Gdiplus::Image> egg[EggIntro::kImageCount];     // 卵のアニメーションの画像 (無ければロゴを出す)
            bool hasEgg = false;
            // 3D ロゴと同じ見た目の絵 (粒子が集まってクロームのロゴになる)。画像があればこちらを使う
            std::unique_ptr<BootSplashLogo> logo3D;
            bool hasLogo3D = false;
            std::vector<uint32_t> pixels;
            std::vector<EggIntro::Item> items;
            float shown = 0.0f;             // 表示中のゲージ (目標へなめらかに近づける)
            double completeAt = -1.0;       // ゲージが満タンになった時刻
            double previewStart = 0.0;
        };
        Painter* gPainter = nullptr;

        void Paint(HDC hdc) {
            using namespace Gdiplus;
            Bitmap back(kWindowWidth, kWindowHeight, PixelFormat32bppARGB);
            Graphics g(&back);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);

            SolidBrush background(ToColor(gLook.background));
            g.FillRectangle(&background, 0, 0, kWindowWidth, kWindowHeight);
            // 上の細い帯 (アクセントの色)
            SolidBrush accent(ToColor(gLook.accent));
            g.FillRectangle(&accent, 0, 0, kWindowWidth, 4);

            const double now = Now();
            if (gPainter->hasEgg) {
                // 卵 : 準備の間ずっとコンコン打ち付け、進み具合でひびが増える。終わったらパカッと開いてロゴが落ちてくる
                const float t = static_cast<float>(now - gPainter->previewStart);
                const float completeTime = gPainter->completeAt < 0.0 ? -1.0f : static_cast<float>(gPainter->completeAt - gPainter->previewStart);
                EggIntro::Splash(t, gPainter->shown, completeTime, gPainter->items);
                // 床の線 (打ち付ける所)。開いたら消える
                if (completeTime < 0.0f) {
                    Pen floorPen(ToColor(gLook.accent, 0.25f), 1.0f);
                    g.DrawLine(&floorPen, 200.0f, 186.5f, 440.0f, 186.5f);
                }
                for (const EggIntro::Item& item : gPainter->items) {
                    if (item.alpha <= 0.0f) continue;
                    if (item.image == EggIntro::kChip) {
                        SolidBrush chip(Color(static_cast<BYTE>(255.0f * (std::min)(item.alpha, 1.0f)), 255, 190, 90));
                        g.FillEllipse(&chip, item.cx - item.w * 0.5f, item.cy - item.h * 0.5f, item.w, item.h);
                        continue;
                    }
                    Gdiplus::Image* image = gPainter->egg[item.image].get();
                    if (!image) continue;
                    const GraphicsState state = g.Save();
                    g.TranslateTransform(item.cx, item.cy);
                    g.RotateTransform(item.rotation);
                    ColorMatrix matrix = { { { 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 0, 1, 0, 0 }, { 0, 0, 0, (std::min)(item.alpha, 1.0f), 0 }, { 0, 0, 0, 0, 1 } } };
                    ImageAttributes attributes;
                    attributes.SetColorMatrix(&matrix);
                    g.DrawImage(image, RectF(-item.w * 0.5f, -item.h * 0.5f, item.w, item.h), 0.0f, 0.0f,
                        static_cast<REAL>(image->GetWidth()), static_cast<REAL>(image->GetHeight()), UnitPixel, &attributes);
                    g.Restore(state);
                }
            } else if (gPainter->logo && gPainter->logo->GetLastStatus() == Ok && gPainter->logo->GetWidth() > 0) {
                // 卵の画像が無いとき : ロゴ (上の方、真ん中)
                const float maxWidth = kWindowWidth - 120.0f, maxHeight = 170.0f;
                const float w0 = static_cast<float>(gPainter->logo->GetWidth()), h0 = static_cast<float>(gPainter->logo->GetHeight());
                const float scale = (std::min)(maxWidth / w0, maxHeight / h0);
                const float w = w0 * scale, h = h0 * scale;
                g.DrawImage(gPainter->logo.get(), RectF((kWindowWidth - w) * 0.5f, 40.0f + (maxHeight - h) * 0.5f, w, h));
            }

            std::wstring text, detail;
            bool complete = false;
            {
                std::lock_guard<std::mutex> lock(gState.mutex);
                text = gState.text;
                detail = gState.detail;
                complete = gState.complete;
            }
            const bool done = gPainter->completeAt >= 0.0;
            if (done) { text = L"Complete!"; detail.clear(); }

            FontFamily yuGothic(L"Yu Gothic UI");
            const FontFamily* family = yuGothic.GetLastStatus() == Ok ? &yuGothic : FontFamily::GenericSansSerif();
            Font bigFont(family, 15.0f, FontStyleBold, UnitPixel);
            Font smallFont(family, 12.0f, FontStyleRegular, UnitPixel);
            SolidBrush white(Color(240, 240, 245));
            SolidBrush gray(Color(150, 150, 160));
            const float left = 40.0f, right = kWindowWidth - 40.0f;
            const float barY = 278.0f;

            g.DrawString(text.c_str(), -1, &bigFont, PointF(left, barY - 28.0f), done ? &accent : &white);
            // パーセント (右寄せ)
            wchar_t percent[16];
            swprintf_s(percent, L"%d%%", static_cast<int>(gPainter->shown * 100.0f + 0.5f));
            StringFormat rightAlign;
            rightAlign.SetAlignment(StringAlignmentFar);
            g.DrawString(percent, -1, &bigFont, RectF(left, barY - 28.0f, right - left, 24.0f), &rightAlign, done ? &accent : &white);

            // ゲージ
            SolidBrush track(ToColor(gLook.accent, 0.18f));
            g.FillRectangle(&track, RectF(left, barY, right - left, 6.0f));
            g.FillRectangle(&accent, RectF(left, barY, (right - left) * gPainter->shown, 6.0f));

            // 細かいこと (読んでいるファイルなど)。長ければ「…」で切る
            if (!detail.empty()) {
                StringFormat ellipsis;
                ellipsis.SetTrimming(StringTrimmingEllipsisPath);
                ellipsis.SetFormatFlags(StringFormatFlagsNoWrap);
                g.DrawString(detail.c_str(), -1, &smallFont, RectF(left, barY + 12.0f, right - left, 18.0f), &ellipsis, &gray);
            }
            g.DrawString(L"EGGEngine", -1, &smallFont, PointF(left, kWindowHeight - 28.0f), &gray);

            Graphics screen(hdc);
            screen.DrawImage(&back, 0, 0);
        }

        // 3D ロゴの見た目 : 暗い部屋で粒子が集まり、ゲージが進むほどロゴがクロームになる。下に今やっていることと銀のゲージ
        void PaintLogo3D(HDC hdc) {
            using namespace Gdiplus;
            const double now = Now();
            gPainter->logo3D->Render(now, gPainter->shown, gPainter->completeAt, gPainter->pixels);
            Bitmap back(kWindowWidth, kWindowHeight, kWindowWidth * 4, PixelFormat32bppARGB, reinterpret_cast<BYTE*>(gPainter->pixels.data()));
            Graphics g(&back);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

            std::wstring text, detail;
            {
                std::lock_guard<std::mutex> lock(gState.mutex);
                text = gState.text;
                detail = gState.detail;
            }
            const bool done = gPainter->completeAt >= 0.0;
            if (done) { text = L"Complete!"; detail.clear(); }

            FontFamily yuGothic(L"Yu Gothic UI");
            const FontFamily* family = yuGothic.GetLastStatus() == Ok ? &yuGothic : FontFamily::GenericSansSerif();
            Font bigFont(family, 14.0f, FontStyleBold, UnitPixel);
            Font smallFont(family, 11.0f, FontStyleRegular, UnitPixel);
            SolidBrush white(Color(235, 236, 242));
            SolidBrush gray(Color(120, 122, 132));
            const float left = 40.0f, right = kWindowWidth - 40.0f;
            const float barY = 300.0f;

            g.DrawString(text.c_str(), -1, &bigFont, PointF(left, barY - 26.0f), &white);
            wchar_t percent[16];
            swprintf_s(percent, L"%d%%", static_cast<int>(gPainter->shown * 100.0f + 0.5f));
            StringFormat rightAlign;
            rightAlign.SetAlignment(StringAlignmentFar);
            g.DrawString(percent, -1, &bigFont, RectF(left, barY - 26.0f, right - left, 22.0f), &rightAlign, &white);

            // ゲージ : 細い銀の線。先端が光る
            SolidBrush track(Color(30, 255, 255, 255));
            g.FillRectangle(&track, RectF(left, barY, right - left, 2.0f));
            const float fill = (right - left) * gPainter->shown;
            if (fill > 0.5f) {
                LinearGradientBrush silver(PointF(left, barY), PointF(left + fill + 1.0f, barY), Color(150, 150, 156, 168), Color(255, 240, 244, 252));
                g.FillRectangle(&silver, RectF(left, barY, fill, 2.0f));
                const float headX = left + fill;
                SolidBrush halo(Color(55, 200, 215, 255));
                g.FillEllipse(&halo, RectF(headX - 6.0f, barY - 5.0f, 12.0f, 12.0f));
                SolidBrush head(Color(230, 245, 248, 255));
                g.FillEllipse(&head, RectF(headX - 2.0f, barY - 1.0f, 4.0f, 4.0f));
            }

            if (!detail.empty()) {
                StringFormat ellipsis;
                ellipsis.SetTrimming(StringTrimmingEllipsisPath);
                ellipsis.SetFormatFlags(StringFormatFlagsNoWrap);
                g.DrawString(detail.c_str(), -1, &smallFont, RectF(left, barY + 9.0f, right - left, 16.0f), &ellipsis, &gray);
            }
            g.DrawString(L"EGGEngine", -1, &smallFont, PointF(left, kWindowHeight - 24.0f), &gray);

            Graphics screen(hdc);
            screen.DrawImage(&back, 0, 0);
        }

        LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
            switch (msg) {
            case WM_TIMER: {
                // プレビュー : 2.5 秒でゲージが進むふり
                if (gState.preview) {
                    const float t = static_cast<float>((Now() - gPainter->previewStart) / 2.5);
                    std::lock_guard<std::mutex> lock(gState.mutex);
                    const int stage = (std::min)(static_cast<int>(t * kStageCount), kStageCount - 1);
                    static const wchar_t* kTexts[] = { L"起動中…", L"シェーダーをコンパイル中…", L"エディタを準備中…", L"スクリプトをコンパイル中…", L"シーンを読み込み中…" };
                    gState.stage = stage;
                    gState.text = kTexts[stage];
                    gState.detail = L"(プレビュー)";
                    gState.expected[stage] = 10;
                    gState.ticks[stage] = static_cast<int>((t * kStageCount - stage) * 10.0f);
                    if (t >= 1.0f) gState.complete = true;
                }
                const float target = TargetProgress();
                bool complete;
                { std::lock_guard<std::mutex> lock(gState.mutex); complete = gState.complete; }
                // 目標へなめらかに近づける (終わったら速く満タンへ)
                const float speed = complete ? 0.25f : 0.12f;
                gPainter->shown += (target - gPainter->shown) * speed;
                if (complete && target - gPainter->shown < 0.002f) gPainter->shown = 1.0f;
                if (gPainter->shown >= 1.0f && complete) {
                    // 満タンになったら、卵が割れてロゴが落ちるのを見せてから、「Complete!」を見せて閉じる
                    if (gPainter->completeAt < 0.0) gPainter->completeAt = Now();
                    else {
                        const double animation = gPainter->hasLogo3D ? static_cast<double>(BootSplashLogo::kCompleteLength)
                                               : gPainter->hasEgg ? EggIntro::SplashCompleteLength() : 0.0;
                        if (Now() - gPainter->completeAt >= animation + gLook.completeHold) { DestroyWindow(hwnd); return 0; }
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC hdc = BeginPaint(hwnd, &ps);
                if (gPainter->hasLogo3D) PaintLogo3D(hdc);
                else Paint(hdc);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_NCHITTEST: {
                // どこを掴んでも動かせる
                const LRESULT hit = DefWindowProcW(hwnd, msg, wparam, lparam);
                return hit == HTCLIENT ? HTCAPTION : hit;
            }
            case WM_DESTROY:
                KillTimer(hwnd, kTimerId);
                PostQuitMessage(0);
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }

        void ThreadMain() {
            Gdiplus::GdiplusStartupInput input;
            ULONG_PTR token = 0;
            Gdiplus::GdiplusStartup(&token, &input, nullptr);
            {
                Painter painter;
                gPainter = &painter;
                painter.previewStart = Now();
                if (!gLook.logo.empty()) painter.logo.reset(Gdiplus::Image::FromFile(gLook.logo.c_str()));
                // 卵のアニメーションの画像 (Release の起動演出と同じもの)
                painter.hasEgg = true;
                for (int i = 0; i < EggIntro::kImageCount; ++i) {
                    const char* name = EggIntro::FileName(static_cast<EggIntro::Image>(i));
                    if (!name) continue;
                    std::error_code ec;
                    const std::filesystem::path path = std::filesystem::absolute(std::string(EggIntro::kDirectory) + name + ".png", ec);
                    if (std::filesystem::exists(path, ec)) painter.egg[i].reset(Gdiplus::Image::FromFile(path.wstring().c_str()));
                    if (!painter.egg[i] || painter.egg[i]->GetLastStatus() != Gdiplus::Ok) { painter.egg[i].reset(); painter.hasEgg = false; }
                }

                // 3D ロゴと同じ見た目の絵 (EngineResources/Textures/Splash/)
                {
                    std::error_code ec;
                    const std::filesystem::path directory = std::filesystem::absolute("EngineResources/Textures/Splash", ec);
                    painter.logo3D = std::make_unique<BootSplashLogo>();
                    painter.hasLogo3D = !ec && painter.logo3D->Load(directory.wstring());
                }

                HINSTANCE instance = GetModuleHandleW(nullptr);
                WNDCLASSEXW wc{};
                wc.cbSize = sizeof(wc);
                wc.lpfnWndProc = WindowProc;
                wc.hInstance = instance;
                wc.hCursor = LoadCursor(nullptr, IDC_APPSTARTING);
                wc.lpszClassName = L"EGGEngineBootSplash";
                RegisterClassExW(&wc);

                // 画面の真ん中 (作業領域の中央)
                RECT work{};
                SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
                const int x = work.left + (work.right - work.left - kWindowWidth) / 2;
                const int y = work.top + (work.bottom - work.top - kWindowHeight) / 2;
                gWindow = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"EGGEngine", WS_POPUP,
                    x, y, kWindowWidth, kWindowHeight, nullptr, nullptr, instance, nullptr);
                if (gWindow) {
                    // 角を丸くする
                    HRGN region = CreateRoundRectRgn(0, 0, kWindowWidth + 1, kWindowHeight + 1, 14, 14);
                    SetWindowRgn(gWindow, region, FALSE);
                    ShowWindow(gWindow, SW_SHOW);
                    UpdateWindow(gWindow);
                    SetTimer(gWindow, kTimerId, 16, nullptr);
                    MSG msg{};
                    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                }
                gWindow = nullptr;
                UnregisterClassW(wc.lpszClassName, instance);
                gPainter = nullptr;
            }
            Gdiplus::GdiplusShutdown(token);
            gClosed = true;
        }

        void StartThread(bool preview) {
            const BootScreenSettings& s = ProjectSettings::Get().bootScreen;
            std::error_code ec;
            gLook.logo = std::filesystem::exists(s.logo, ec) ? std::filesystem::absolute(s.logo, ec).wstring() : std::wstring();
            std::copy(std::begin(s.background), std::end(s.background), gLook.background);
            std::copy(std::begin(s.accent), std::end(s.accent), gLook.accent);
            gLook.completeHold = (std::max)(s.completeHold, 0.0f);
            {
                std::lock_guard<std::mutex> lock(gState.mutex);
                gState.text = L"起動中…";
                gState.detail.clear();
                gState.stage = 0;
                std::fill(std::begin(gState.ticks), std::end(gState.ticks), 0);
                std::fill(std::begin(gState.expected), std::end(gState.expected), 0);
                gState.complete = false;
                gState.preview = preview;
            }
            if (!preview) LoadStats();
            gClosed = false;
            gThread = std::thread(ThreadMain);
        }
    }

    void Begin() {
#ifdef EGG_EDITOR
        const BootScreenSettings& s = ProjectSettings::Get().bootScreen;
        const bool show = s.enabled && s.showInEditor;
#else
        const bool show = false;        // Release は別ウィンドウを出さず、ゲームのウィンドウの中で起動演出をする (EngineScreens)
#endif
        if (!show || gActive.load() || gThread.joinable()) return;
        StartThread(false);
        gActive = true;
    }

    bool IsActive() { return gActive.load(); }

    bool KeepMainWindowHidden() {
#ifdef EGG_EDITOR
        return IsActive();
#else
        return ProjectSettings::Get().bootScreen.enabled;     // 起動演出の最初の真っ暗な絵を出してから見せる
#endif
    }

    void SetStage(Stage stage, const std::string& text) {
        if (!gActive.load()) return;
        std::lock_guard<std::mutex> lock(gState.mutex);
        gState.stage = (std::clamp)(static_cast<int>(stage), 0, kStageCount - 1);
        gState.text = Widen(text);
        gState.detail.clear();
    }

    void Tick(const std::string& detail) {
        if (!gActive.load()) return;
        std::lock_guard<std::mutex> lock(gState.mutex);
        ++gState.ticks[gState.stage];
        if (!detail.empty()) gState.detail = Widen(detail);
    }

    void Finish() {
        if (!gActive.load()) return;
        {
            std::lock_guard<std::mutex> lock(gState.mutex);
            gState.complete = true;
        }
        SaveStats();
        // 「Complete!」を見せて閉じるまで待つ (長くても 5 秒)
        const double start = Now();
        while (!gClosed.load() && Now() - start < 5.0) Sleep(10);
        if (gWindow && !gClosed.load()) PostMessageW(gWindow, WM_CLOSE, 0, 0);
        if (gThread.joinable()) gThread.join();
        gActive = false;
        // ゲームのウィンドウを出す
        if (HWND main = WindowApp::GetInstance()->GetHwnd()) {
            ShowWindow(main, SW_SHOW);
            SetForegroundWindow(main);
        }
    }

    void Preview() {
        if (gActive.load()) return;
        if (gThread.joinable()) {
            if (!gClosed.load()) return;      // まだプレビュー中
            gThread.join();
        }
        StartThread(true);      // 待たない (閉じたら、次の Preview / 終了時に片付ける)
    }

    void Shutdown() {
        if (gWindow && !gClosed.load()) PostMessageW(gWindow, WM_CLOSE, 0, 0);
        if (gThread.joinable()) gThread.join();
        gActive = false;
    }

} // namespace BootSplash
} // namespace EGGEngine
