#include "Input.h"
#include <cassert>
#include <cstring>

namespace EGGEngine {


	void Input::Initialize(HINSTANCE hInstance, HWND hwnd) {
		HRESULT hr;

		// DirectInput オブジェクト生成
		hr = DirectInput8Create(
			hInstance,
			DIRECTINPUT_VERSION,
			IID_IDirectInput8,
			reinterpret_cast<void**>(&directInput_),
			nullptr);
		assert(SUCCEEDED(hr));

		// キーボードデバイス生成
		hr = directInput_->CreateDevice(GUID_SysKeyboard, &keyboard_, nullptr);
		assert(SUCCEEDED(hr));

		// データフォーマット設定
		hr = keyboard_->SetDataFormat(&c_dfDIKeyboard);
		assert(SUCCEEDED(hr));

		// 協調レベル設定
		hr = keyboard_->SetCooperativeLevel(
			hwnd,
			DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
		assert(SUCCEEDED(hr));
	}

	void Input::Update() {
		// 前フレームのキー状態を保存
		std::memcpy(preKey_, key_, sizeof(key_));

		// 現在のキー状態を取得
		keyboard_->Acquire();
		keyboard_->GetDeviceState(sizeof(key_), key_);
	}

	bool Input::IsKeyDown(uint8_t keyCode) const {
		return (key_[keyCode] & 0x80) != 0;
	}

	bool Input::IsKeyTriggered(uint8_t keyCode) const {
		return (key_[keyCode] & 0x80) != 0 && (preKey_[keyCode] & 0x80) == 0;
	}

	bool Input::IsKeyReleased(uint8_t keyCode) const {
		return (key_[keyCode] & 0x80) == 0 && (preKey_[keyCode] & 0x80) != 0;
	}

}