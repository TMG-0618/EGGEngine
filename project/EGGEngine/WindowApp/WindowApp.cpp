#include "WindowApp.h"
#include <cassert>
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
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

#ifndef EGG_EDITOR
	case WM_SYSKEYDOWN:
		// ゲーム (exe) : Alt + Enter でフルスクリーン ⇄ ウィンドウ (保存する)
		if (wparam == VK_RETURN && (lparam & (1 << 29))) {
			if (auto* w = GetInstance()) w->SetResolution(0, 0, !w->IsFullscreen());
			return 0;
		}
		break;
	case WM_SYSCHAR:
		if (wparam == VK_RETURN) return 0;      // Alt + Enter の「ポン」という音を鳴らさない
		break;
#endif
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

// ============================================================
// 画面の大きさ・フルスクリーン
// ============================================================
namespace EGGEngine { bool IsEditorVisible(); }   // EGGEngine.cpp (F12 でエディタを隠しているか)

namespace {
	// ウィンドウのあるモニターの全体 / 作業領域 (タスクバーを除く)
	bool MonitorRects(HWND hwnd, RECT& full, RECT& work) {
		HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
		MONITORINFO info{};
		info.cbSize = sizeof(info);
		if (!monitor || !GetMonitorInfo(monitor, &info)) return false;
		full = info.rcMonitor;
		work = info.rcWork;
		return true;
	}
}

std::vector<WindowApp::DisplayMode> WindowApp::GetDisplayModes() const {
	static const int32_t kSizes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };
	std::vector<DisplayMode> modes;
	RECT full{}, work{};
	const bool haveMonitor = hwnd_ && MonitorRects(hwnd_, full, work);
	for (const auto& s : kSizes) {
		if (haveMonitor && !modes.empty()) {
			// 枠を含めたウィンドウが、作業領域に収まる大きさだけ (1280x720 はいつも出す)
			RECT r{ 0, 0, s[0], s[1] };
			AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
			if (r.right - r.left > work.right - work.left || r.bottom - r.top > work.bottom - work.top) continue;
		}
		modes.push_back(DisplayMode{ s[0], s[1], false });
	}
	modes.push_back(DisplayMode{ 0, 0, true });
	return modes;
}

int WindowApp::GetDisplayModeIndex() const {
	const std::vector<DisplayMode> modes = GetDisplayModes();
	for (size_t i = 0; i < modes.size(); ++i) {
		if (modes[i].fullscreen) { if (fullscreen_) return static_cast<int>(i); continue; }
		if (!fullscreen_ && modes[i].width == windowedWidth_ && modes[i].height == windowedHeight_) return static_cast<int>(i);
	}
	return -1;
}

std::string WindowApp::GetDisplayModeName(int index) const {
	const std::vector<DisplayMode> modes = GetDisplayModes();
	if (index < 0 || index >= static_cast<int>(modes.size())) {
		char text[64];
		std::snprintf(text, sizeof(text), "%d \xC3\x97 %d", windowedWidth_, windowedHeight_);     // ×
		return text;
	}
	if (modes[index].fullscreen) return "\xE3\x83\x95\xE3\x83\xAB\xE3\x82\xB9\xE3\x82\xAF\xE3\x83\xAA\xE3\x83\xBC\xE3\x83\xB3";  // フルスクリーン
	char text[64];
	std::snprintf(text, sizeof(text), "%d \xC3\x97 %d", modes[index].width, modes[index].height);
	return text;
}

void WindowApp::SetDisplayModeIndex(int index, bool save) {
	const std::vector<DisplayMode> modes = GetDisplayModes();
	if (modes.empty()) return;
	if (index < 0) index = 0;
	if (index >= static_cast<int>(modes.size())) index = static_cast<int>(modes.size()) - 1;
	const DisplayMode& m = modes[index];
	SetResolution(m.fullscreen ? windowedWidth_ : m.width, m.fullscreen ? windowedHeight_ : m.height, m.fullscreen, save);
}

void WindowApp::SetResolution(int32_t width, int32_t height, bool fullscreen, bool save) {
	if (width > 0 && height > 0) { windowedWidth_ = width; windowedHeight_ = height; }
	fullscreen_ = fullscreen;
	if (CanChangeWindow()) {
		if (fullscreen_) ApplyFullscreen();
		else ApplyWindowed(windowedWidth_, windowedHeight_);
	}
	if (save) SaveDisplaySettings();
}

bool WindowApp::CanChangeWindow() const {
	if (!hwnd_) return false;
#ifdef EGG_EDITOR
	// エディタの画面が出ている間は、エディタのウィンドウを変えない
	if (EGGEngine::IsEditorVisible()) return false;
#endif
	return true;
}

void WindowApp::ApplyWindowed(int32_t width, int32_t height) {
	const bool visible = IsWindowVisible(hwnd_) != FALSE;
	SetWindowLongPtr(hwnd_, GWL_STYLE, WS_OVERLAPPEDWINDOW | (visible ? WS_VISIBLE : 0));
	RECT r{ 0, 0, width, height };
	AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
	const int w = r.right - r.left, h = r.bottom - r.top;
	int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
	RECT full{}, work{};
	if (MonitorRects(hwnd_, full, work)) {
		// 作業領域の真ん中に (はみ出すなら左上をそろえる)
		x = work.left + (std::max)(0, static_cast<int>((work.right - work.left - w) / 2));
		y = work.top + (std::max)(0, static_cast<int>((work.bottom - work.top - h) / 2));
	}
	SetWindowPos(hwnd_, HWND_NOTOPMOST, x, y, w, h, SWP_FRAMECHANGED | SWP_NOOWNERZORDER | (visible ? SWP_SHOWWINDOW : 0));
}

void WindowApp::ApplyFullscreen() {
	RECT full{}, work{};
	if (!MonitorRects(hwnd_, full, work)) return;
	const bool visible = IsWindowVisible(hwnd_) != FALSE;
	SetWindowLongPtr(hwnd_, GWL_STYLE, WS_POPUP | (visible ? WS_VISIBLE : 0));
	SetWindowPos(hwnd_, HWND_TOP, full.left, full.top, full.right - full.left, full.bottom - full.top,
		SWP_FRAMECHANGED | SWP_NOOWNERZORDER | (visible ? SWP_SHOWWINDOW : 0));
}

bool WindowApp::SaveDisplaySettings() const {
	const std::filesystem::path file(kDisplaySettingsPath);
	std::error_code ec;
	if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
	std::ofstream out(file, std::ios::binary | std::ios::trunc);
	if (!out) return false;
	char text[160];
	std::snprintf(text, sizeof(text), "{\n    \"width\": %d,\n    \"height\": %d,\n    \"fullscreen\": %s\n}\n",
		windowedWidth_, windowedHeight_, fullscreen_ ? "true" : "false");
	out << text;
	return static_cast<bool>(out);
}

bool WindowApp::LoadDisplaySettings() {
	std::ifstream in(std::filesystem::path(kDisplaySettingsPath), std::ios::binary);
	if (!in) return false;
	std::stringstream ss;
	ss << in.rdbuf();
	const std::string s = ss.str();
	auto readInt = [&s](const char* key, int32_t fallback) {
		const size_t at = s.find(key);
		if (at == std::string::npos) return fallback;
		const size_t colon = s.find(':', at);
		if (colon == std::string::npos) return fallback;
		return static_cast<int32_t>(std::atoi(s.c_str() + colon + 1));
	};
	const int32_t w = readInt("\"width\"", windowedWidth_);
	const int32_t h = readInt("\"height\"", windowedHeight_);
	const size_t f = s.find("\"fullscreen\"");
	const bool fs = f != std::string::npos && s.find("true", f) != std::string::npos && s.find("true", f) < s.find('}', f);
	if (w < 320 || h < 180) return false;
	SetResolution(w, h, fs, false);
	return true;
}