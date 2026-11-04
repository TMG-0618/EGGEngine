#include "WindowApp.h"
#include <cassert>
#include <shellapi.h>
#include "EGGEngine/Core/BootSplash.h"
#pragma comment(lib, "shell32.lib")

void WindowApp::Initialize(const wchar_t* title, int32_t width, int32_t height) {
	width_ = width;
	height_ = height;
	wc_.lpfnWndProc = WindowProc;
	wc_.lpszClassName = L"MyEngineWindowClass";
	wc_.hInstance = GetModuleHandle(nullptr);
	wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc_.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));     // 最初の絵が出るまでは真っ黒 (白く光らないように)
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

	DragAcceptFiles(hwnd_, TRUE);
	// 起動画面 (BootSplash) が出ている間は隠しておく (準備が終わったら BootSplash::Finish が出す)
	if (!EGGEngine::BootSplash::KeepMainWindowHidden()) ShowWindow(hwnd_, SW_SHOW);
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
	case WM_CLOSE:
		// 閉じてよいか聞く (だめなら閉じない。閉じてよいなら DefWindowProc がウィンドウを壊して WM_DESTROY が来る)
		if (auto* w = GetInstance(); w && w->onCloseRequested_ && !w->onCloseRequested_()) return 0;
		break;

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

	case WM_DROPFILES: {
		HDROP drop = (HDROP)wparam;
		std::vector<std::filesystem::path> files;
		if (auto* w = GetInstance()) DragQueryPoint(drop, &w->lastDropPoint_);	// 落とされた位置 (ウィンドウの中の座標)
		UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
		for (UINT i = 0; i < n; ++i) {
			UINT len = DragQueryFileW(drop, i, nullptr, 0);
			std::wstring buf(len + 1, L'\0');
			DragQueryFileW(drop, i, buf.data(), len + 1);
			buf.resize(len);
			files.emplace_back(buf);
		}
		DragFinish(drop);
		if (auto* w = GetInstance(); w && w->onDropFiles_) w->onDropFiles_(files);
		return 0;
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