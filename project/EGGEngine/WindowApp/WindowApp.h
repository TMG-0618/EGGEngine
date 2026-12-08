#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>
#include <functional>
#include <vector>
#include <filesystem>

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

	void RequestQuit();

	// ---- 画面の大きさ・フルスクリーン (ゲームのオプション画面の「画面」、スクリプトの Screen::) ----
	//   選べるのは 16:9 のウィンドウ (1280x720 / 1600x900 / 1920x1080 / 2560x1440 / 3840x2160 のうち、モニターに収まるもの)
	//   と、最後にフルスクリーン (枠なしでモニター全体を覆うウィンドウ)。UI は 1280x720 を基準に拡大されるので 16:9 にそろえている
	//   選んだ物は SaveData/DisplaySettings.json に保存し、ゲーム (exe) は起動時に読んで反映する
	//   エディタでは、エディタの画面が出ている間はウィンドウを変えない (保存だけ。F12 でエディタを隠すと反映する)
	struct DisplayMode { int32_t width; int32_t height; bool fullscreen; };
	std::vector<DisplayMode> GetDisplayModes() const;
	int GetDisplayModeIndex() const;                        // 今の状態に合う番号 (合う物が無ければ -1)
	std::string GetDisplayModeName(int index) const;        // "1280 × 720" / "フルスクリーン" (UTF-8)
	void SetDisplayModeIndex(int index, bool save = true);
	void SetResolution(int32_t width, int32_t height, bool fullscreen, bool save = true);
	bool IsFullscreen() const { return fullscreen_; }
	bool LoadDisplaySettings();                             // 保存した設定を読んで反映する (無ければ false)
	bool SaveDisplaySettings() const;
	static constexpr const char* kDisplaySettingsPath = "SaveData/DisplaySettings.json";

	using DropFilesCallback = std::function<void(const std::vector<std::filesystem::path>&)>;
	void SetDropFilesCallback(DropFilesCallback cb) { onDropFiles_ = std::move(cb); }
	// 最後にファイルが落とされた位置 (ウィンドウの中の座標。コールバックの中で、どこに落とされたかを見る用)
	POINT GetLastDropPoint() const { return lastDropPoint_; }

	// × ボタン・Alt+F4 で閉じる前に呼ぶ。false を返すと閉じない (エディタの「保存していない変更」の確認用)
	using CloseRequestCallback = std::function<bool()>;
	void SetCloseRequestCallback(CloseRequestCallback cb) { onCloseRequested_ = std::move(cb); }


private:
	static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

	WNDCLASS wc_ = {};
	HWND     hwnd_ = nullptr;
	int32_t  width_ = 0;
	int32_t  height_ = 0;
	static WindowApp* instance_;
	bool resized_ = false;

	DropFilesCallback onDropFiles_;
	CloseRequestCallback onCloseRequested_;
	POINT lastDropPoint_{ 0, 0 };
	// 画面の大きさ・フルスクリーン
	void ApplyWindowed(int32_t width, int32_t height);
	void ApplyFullscreen();
	bool CanChangeWindow() const;
	bool fullscreen_ = false;
	int32_t windowedWidth_ = 1280;      // フルスクリーンをやめたときに戻す大きさ
	int32_t windowedHeight_ = 720;
};