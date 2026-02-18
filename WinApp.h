#pragma once
#include <Windows.h>
#include <cstdint>

class WinApp {
public:
    // 静的なウィンドウプロシージャ（OSからのメッセージを受け取る窓口）
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    // 初期化
    void Initialize();

    // 更新処理（メッセージのチェック）
    bool ProcessMessage();

    // 終了処理
    void Finalize();

    // ゲッター
    HWND GetHwnd() const { return hwnd_; }
    HINSTANCE GetHinstance() const { return GetModuleHandle(nullptr); }

    // 定数
    static const int32_t kClientWidth = 1280;
    static const int32_t kClientHeight = 720;

private:
    HWND hwnd_ = nullptr;
    WNDCLASS wc_{};
};
