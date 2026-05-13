#pragma once
#include <Windows.h>
#include <cstdint>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

/// <summary>
/// キーボード入力クラス (DirectInput)
/// </summary>
class Input {
public:
	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name="hInstance">アプリのインスタンスハンドル</param>
	/// <param name="hwnd">ウィンドウハンドル</param>
	void Initialize(HINSTANCE hInstance, HWND hwnd);

	/// <summary>
	/// 毎フレーム呼ぶ更新処理
	/// </summary>
	void Update();

	/// <summary>
	/// キーが押されているか
	/// </summary>
	bool IsKeyDown(uint8_t keyCode) const;

	/// <summary>
	/// キーが押された瞬間か (前フレームは離れていて今フレームは押されている)
	/// </summary>
	bool IsKeyTriggered(uint8_t keyCode) const;

	/// <summary>
	/// キーが離された瞬間か (前フレームは押されていて今フレームは離れている)
	/// </summary>
	bool IsKeyReleased(uint8_t keyCode) const;

private:
	IDirectInput8* directInput_ = nullptr;
	IDirectInputDevice8* keyboard_ = nullptr;

	BYTE key_[256] = {};  // 現在フレームのキー状態
	BYTE preKey_[256] = {};  // 前フレームのキー状態
};
