#pragma once
#include <Windows.h>
#include <cstdint>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

namespace EGGEngine {

	/// <summary>
	/// キーボード・マウス入力クラス (DirectInput)
	/// </summary>
	class Input {
	public:

		/// <summary>
		/// マウスボタンの識別子
		/// </summary>
		enum class MouseButton : uint8_t {
			Left = 0,  // 左クリック
			Right = 1,  // 右クリック
			Wheel = 2,  // ホイールクリック
			Side1 = 3,  // サイドボタン1 (戻る)
			Side2 = 4,  // サイドボタン2 (進む)
		};
		/// <summary>シングルトンインスタンスを取得する</summary>
		static Input* GetInstance() {
			static Input instance;
			return &instance;
		}
		/// <summary>
		/// 初期化
		/// </summary>
		/// <param name="hInstance">アプリのインスタンスハンドル</param>
		/// <param name="hwnd">ウィンドウハンドル</param>
		void Initialize(const HINSTANCE& hInstance, HWND hwnd);

		/// <summary>
		/// 毎フレーム呼ぶ更新処理
		/// </summary>
		void Update();

		//------------------------------
		// キーボード
		//------------------------------

		/// <summary>キーが押されている間 true</summary>
		bool IsKeyDown(uint8_t keyCode) const;

		/// <summary>キーが押された瞬間だけ true</summary>
		bool IsKeyTriggered(uint8_t keyCode) const;

		/// <summary>キーが離された瞬間だけ true</summary>
		bool IsKeyReleased(uint8_t keyCode) const;

		//------------------------------
		// マウスボタン
		//------------------------------

		/// <summary>マウスボタンが押されている間 true</summary>
		bool IsMouseButtonDown(MouseButton button) const;

		/// <summary>マウスボタンが押された瞬間だけ true</summary>
		bool IsMouseButtonTriggered(MouseButton button) const;

		/// <summary>マウスボタンが離された瞬間だけ true</summary>
		bool IsMouseButtonReleased(MouseButton button) const;

		//------------------------------
		// マウス移動・ホイール
		//------------------------------

		/// <summary>フレーム間のマウス移動量 X (相対値)</summary>
		int32_t GetMouseDeltaX() const { return mouseState_.lX; }

		/// <summary>フレーム間のマウス移動量 Y (相対値)</summary>
		int32_t GetMouseDeltaY() const { return mouseState_.lY; }

		/// <summary>ホイールの回転量 (上スクロールが正)</summary>
		int32_t GetMouseWheelDelta() const { return mouseState_.lZ; }

	private:
		// キーボード
		IDirectInput8* directInput_ = nullptr;
		IDirectInputDevice8* keyboard_ = nullptr;
		BYTE key_[256] = {};
		BYTE preKey_[256] = {};

		// マウス
		IDirectInputDevice8* mouse_ = nullptr;
		DIMOUSESTATE2        mouseState_ = {};  // DIMOUSESTATE2 で最大8ボタン対応
		DIMOUSESTATE2        preMouseState_ = {};
	};
}