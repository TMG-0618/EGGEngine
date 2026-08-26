#include "WindowApp.h"
#include <cassert>

void WindowApp::Initialize(const wchar_t* title, int32_t width, int32_t height) {
	width_ = width;
	height_ = height;
	wc_.lpfnWndProc = WindowProc;
	wc_.lpszClassName = L"MyEngineWindowClass";
	wc_.hInstance = GetModuleHandle(nullptr);
	wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);
	RegisterClass(&wc_);

	RECT wrc = { 0, 0, width_, height_ };
	AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, false);

	hwnd_ = CreateWindow(
		wc_.lpszClassName, title,
		WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT,
		wrc.right - wrc.left,
		wrc.bottom - wrc.top,
		nullptr, nullptr,
		wc_.hInstance, nullptr);

	assert(hwnd_ != nullptr);
	ShowWindow(hwnd_, SW_SHOW);
}

bool WindowApp::ProcessMessage() {
	MSG msg{};
	if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
		if (msg.message == WM_QUIT) {
			return true;
		}
	}
	return false;
}

void WindowApp::Finalize() {
	CloseWindow(hwnd_);
}

LRESULT CALLBACK WindowApp::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
#ifdef USE_IMGUI
	if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
		return true;
	}
#endif
	switch (msg) {
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;

	case WM_SIZE:
	{
		auto* window = WindowApp::GetInstance();

		if (window)
		{
			window->SetSize(
				LOWORD(lparam),
				HIWORD(lparam));
		}

		break;
	}

	}
	return DefWindowProc(hwnd, msg, wparam, lparam);
}

WindowApp* WindowApp::GetInstance()
{
	static WindowApp instance;
	return &instance;
}

void WindowApp::RequestQuit()
{
	PostQuitMessage(0);
}