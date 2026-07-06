#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>

#ifdef USE_IMGUI
#include "externals/imgui/imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

/// <summary>
/// Windowの生成・管理クラス
/// </summary>
class WindowApp {
public:
	/// <summary>ウィンドウを作成して表示する</summary>
	/// <param name="title">ウィンドウタイトル</param>
	/// <param name="width">クライアント幅</param>
	/// <param name="height">クライアント高さ</param>
	void Initialize(const wchar_t* title, int32_t width, int32_t height);

	/// <summary>Windowsメッセージを処理する。アプリ終了要求があれば true を返す</summary>
	bool ProcessMessage();

	/// <summary>ウィンドウを閉じる</summary>
	void Finalize();

	// ゲッター
	HWND      GetHwnd()      const { return hwnd_; }
	HINSTANCE GetHInstance() const { return wc_.hInstance; }
	int32_t   GetWidth()     const { return width_; }
	int32_t   GetHeight()    const { return height_; }

	static WindowApp* GetInstance();

	void SetSize(uint32_t width, uint32_t height)
	{
		OutputDebugStringA("WM_SIZE\n");
		width_ = width;
		height_ = height;
		resized_ = true;
	}

	bool IsResized() const
	{
		return resized_;
	}

	void ResetResized()
	{
		resized_ = false;
	}

private:
	static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

	WNDCLASS wc_ = {};
	HWND     hwnd_ = nullptr;
	int32_t  width_ = 0;
	int32_t  height_ = 0;
	static WindowApp* instance_;
	bool resized_ = false;
};