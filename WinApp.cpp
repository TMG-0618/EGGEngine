#include "WinApp.h"

// ウィンドウプロシージャの実装
LRESULT CALLBACK WinApp::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wparam, lparam);
}

void WinApp::Initialize() {
    // 1. ウィンドウクラスの登録
    wc_.lpfnWndProc = WindowProc;
    wc_.lpszClassName = L"CG2WindowClass";
    wc_.hInstance = GetModuleHandle(nullptr);
    wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClass(&wc_);

    // 2. ウィンドウサイズを計算
    RECT wrc = { 0, 0, kClientWidth, kClientHeight };
    AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, false);

    // 3. ウィンドウ生成
    hwnd_ = CreateWindow(
        wc_.lpszClassName,
        L"CG2",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        wrc.right - wrc.left, wrc.bottom - wrc.top,
        nullptr, nullptr, wc_.hInstance, nullptr);

    // 4. ウィンドウ表示
    ShowWindow(hwnd_, SW_SHOW);
}

bool WinApp::ProcessMessage() {
    MSG msg{};
    if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // WM_QUITを受け取ったらfalseを返してループを抜ける
    return msg.message != WM_QUIT;
}

void WinApp::Finalize() {
    CloseWindow(hwnd_);
    UnregisterClass(wc_.lpszClassName, wc_.hInstance);
}