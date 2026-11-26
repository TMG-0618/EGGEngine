#pragma once
#include <Windows.h>
#include <cstdint>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <Xinput.h>
#include<algorithm>
#include<wrl.h>
#pragma comment(lib,"xinput.lib")
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

namespace EGGEngine {

	/// <summary>
	/// キーボード・マウス入力クラス (DirectInput)
	/// </summary>
	class Input {
	public:

		template <class T>using ComPtr = Microsoft::WRL::ComPtr<T>;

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

		/// <summary>
		/// ゲームパッドのボタン
		/// </summary>
		enum class GamePadButton : uint16_t {
			DPadUp = XINPUT_GAMEPAD_DPAD_UP,
			DPadDown = XINPUT_GAMEPAD_DPAD_DOWN,
			DPadLeft = XINPUT_GAMEPAD_DPAD_LEFT,
			DPadRight = XINPUT_GAMEPAD_DPAD_RIGHT,

			Start = XINPUT_GAMEPAD_START,
			Back = XINPUT_GAMEPAD_BACK,

			LeftThumb = XINPUT_GAMEPAD_LEFT_THUMB,
			RightThumb = XINPUT_GAMEPAD_RIGHT_THUMB,

			LeftShoulder = XINPUT_GAMEPAD_LEFT_SHOULDER,
			RightShoulder = XINPUT_GAMEPAD_RIGHT_SHOULDER,

			A = XINPUT_GAMEPAD_A,
			B = XINPUT_GAMEPAD_B,
			X = XINPUT_GAMEPAD_X,
			Y = XINPUT_GAMEPAD_Y,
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

		/// <summary>1 フレーム前にキーが押されていたか (InputActions が「押した瞬間」を調べるのに使う)</summary>
		bool WasKeyDown(uint8_t keyCode) const { return (preKey_[keyCode] & 0x80) != 0; }

		//------------------------------
		// マウスボタン
		//------------------------------

		/// <summary>マウスボタンが押されている間 true</summary>
		bool IsMouseButtonDown(MouseButton button) const;

		/// <summary>マウスボタンが押された瞬間だけ true</summary>
		bool IsMouseButtonTriggered(MouseButton button) const;

		/// <summary>マウスボタンが離された瞬間だけ true</summary>
		bool IsMouseButtonReleased(MouseButton button) const;

		/// <summary>1 フレーム前にマウスボタンが押されていたか</summary>
		bool WasMouseButtonDown(MouseButton button) const { return (preMouseState_.rgbButtons[static_cast<uint8_t>(button)] & 0x80) != 0; }

		//------------------------------
		// マウス移動・ホイール
		//------------------------------

		/// <summary>フレーム間のマウス移動量 X (相対値)</summary>
		int32_t GetMouseDeltaX() const { return mouseState_.lX; }

		/// <summary>フレーム間のマウス移動量 Y (相対値)</summary>
		int32_t GetMouseDeltaY() const { return mouseState_.lY; }

		/// <summary>ホイールの回転量 (上スクロールが正)</summary>
		int32_t GetMouseWheelDelta() const { return mouseState_.lZ; }


		//--------------------------------
		// ゲームパッド
		//--------------------------------
		
		/// <summary>
		/// 接続確認
		/// </summary>
		/// <returns></returns>
		bool IsGamePadConnected() const {
			return gamePadConnected_;
		}

		enum class Device { Keyboard, Gamepad };
		Device GetLastDevice() const { return lastDevice_; }
		bool IsUsingGamePad() const { return lastDevice_ == Device::Gamepad; }

		/// パッドの状態そのまま (previous = true なら 1 フレーム前)
		const XINPUT_GAMEPAD& GetPadState(bool previous = false) const { return previous ? prePadState_.Gamepad : padState_.Gamepad; }

		/// ボタン入力各種
		bool IsGamePadButtonDown(GamePadButton button) const;
		bool IsGamePadButtonTriggered(GamePadButton button) const;
		bool IsGamePadButtonReleased(GamePadButton button) const;

		// スティック入力各種
		float GetLeftStickX() const {
			return std::clamp(
				padState_.Gamepad.sThumbLX / 32767.0f,
				-1.0f,
				1.0f);
		}

		float GetLeftStickY() const {
			return std::clamp(
				padState_.Gamepad.sThumbLY / 32767.0f,
				-1.0f,
				1.0f);
		}

		float GetRightStickX() const {
			return std::clamp(
				padState_.Gamepad.sThumbRX / 32767.0f,
				-1.0f,
				1.0f);
		}

		float GetRightStickY() const {
			return std::clamp(
				padState_.Gamepad.sThumbRY / 32767.0f,
				-1.0f,
				1.0f);
		}

		float GetLeftTrigger() const {
			return padState_.Gamepad.bLeftTrigger / 255.0f;
		}

		float GetRightTrigger() const {
			return padState_.Gamepad.bRightTrigger / 255.0f;
		}

		// トリガー (LT / RT) をボタンのように扱う : threshold (0〜1) より深く押しているか / 押し込んだ瞬間か
		bool IsTriggerDown(bool right, float threshold = 0.5f) const {
			const BYTE now = right ? padState_.Gamepad.bRightTrigger : padState_.Gamepad.bLeftTrigger;
			return now > threshold * 255.0f;
		}
		bool IsTriggerTriggered(bool right, float threshold = 0.5f) const {
			const float limit = threshold * 255.0f;
			const BYTE now = right ? padState_.Gamepad.bRightTrigger : padState_.Gamepad.bLeftTrigger;
			const BYTE before = right ? prePadState_.Gamepad.bRightTrigger : prePadState_.Gamepad.bLeftTrigger;
			return now > limit && before <= limit;
		}

		//振動 (オプションで振動をオフにしていたら、震えない)
		void SetVibration(float left, float right)
		{
			if (!vibrationEnabled_) { left = 0.0f; right = 0.0f; }
			left = std::clamp(left, 0.0f, 1.0f);
			right = std::clamp(right, 0.0f, 1.0f);
			XINPUT_VIBRATION vibration{};

			vibration.wLeftMotorSpeed =
				static_cast<WORD>(left * 65535);

			vibration.wRightMotorSpeed =
				static_cast<WORD>(right * 65535);

			XInputSetState(0, &vibration);
		}

		// 振動のオン / オフ (オプション画面。UIButton の onClick = ToggleVibration、スクリプトの Input::vibrationEnabled)
		//   save = true なら SaveData/InputSettings.json に保存する (次に起動したときも同じ)。オフにした瞬間に止める
		static constexpr const char* kInputSettingsPath = "SaveData/InputSettings.json";
		void SetVibrationEnabled(bool enabled, bool save = true);
		bool IsVibrationEnabled() const { return vibrationEnabled_; }

		//汎用入力(決定ボタンや、戻るボタン、ポーズボタンなど)

		bool IsEnterTrigger();

	private:
		void UpdateLastDevice();
		// キーボード
		IDirectInput8* directInput_ = nullptr;
		ComPtr<IDirectInputDevice8> keyboard_;
		BYTE key_[256] = {};
		BYTE preKey_[256] = {};

		// マウス
		ComPtr<IDirectInputDevice8> mouse_;
		DIMOUSESTATE2        mouseState_ = {};  // DIMOUSESTATE2 で最大8ボタン対応
		DIMOUSESTATE2        preMouseState_ = {};

		//ゲームパッド
		XINPUT_STATE padState_ = {};
		XINPUT_STATE prePadState_ = {};

		bool gamePadConnected_ = false;
		bool vibrationEnabled_ = true;
		Device lastDevice_ = Device::Keyboard;
		bool deviceChecked_ = false;
	};
}