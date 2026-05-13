#include "Input.h"
#include <cassert>
#include <cstring>

void Input::Initialize(HINSTANCE hInstance, HWND hwnd) {
	HRESULT hr;

	//------------------------------
	// DirectInput オブジェクト生成
	//------------------------------
	hr = DirectInput8Create(
		hInstance,
		DIRECTINPUT_VERSION,
		IID_IDirectInput8,
		reinterpret_cast<void**>(&directInput_),
		nullptr);
	assert(SUCCEEDED(hr));

	//------------------------------
	// キーボード初期化
	//------------------------------
	hr = directInput_->CreateDevice(GUID_SysKeyboard, &keyboard_, nullptr);
	assert(SUCCEEDED(hr));

	hr = keyboard_->SetDataFormat(&c_dfDIKeyboard);
	assert(SUCCEEDED(hr));

	hr = keyboard_->SetCooperativeLevel(
		hwnd,
		DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
	assert(SUCCEEDED(hr));

	//------------------------------
	// マウス初期化
	//------------------------------
	hr = directInput_->CreateDevice(GUID_SysMouse, &mouse_, nullptr);
	assert(SUCCEEDED(hr));

	// DIMOUSESTATE2 を使うことでホイールクリック・サイドボタンまで取得できる
	hr = mouse_->SetDataFormat(&c_dfDIMouse2);
	assert(SUCCEEDED(hr));

	hr = mouse_->SetCooperativeLevel(
		hwnd,
		DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
	assert(SUCCEEDED(hr));
}

void Input::Update() {
	//------------------------------
	// キーボード更新
	//------------------------------
	std::memcpy(preKey_, key_, sizeof(key_));

	keyboard_->Acquire();
	keyboard_->GetDeviceState(sizeof(key_), key_);

	//------------------------------
	// マウス更新
	//------------------------------
	preMouseState_ = mouseState_;

	mouse_->Acquire();
	mouse_->GetDeviceState(sizeof(DIMOUSESTATE2), &mouseState_);
}

//==============================================================
// キーボード
//==============================================================

bool Input::IsKeyDown(uint8_t keyCode) const {
	return (key_[keyCode] & 0x80) != 0;
}

bool Input::IsKeyTriggered(uint8_t keyCode) const {
	return (key_[keyCode] & 0x80) != 0 && (preKey_[keyCode] & 0x80) == 0;
}

bool Input::IsKeyReleased(uint8_t keyCode) const {
	return (key_[keyCode] & 0x80) == 0 && (preKey_[keyCode] & 0x80) != 0;
}

//==============================================================
// マウスボタン
//==============================================================

bool Input::IsMouseButtonDown(MouseButton button) const {
	uint8_t idx = static_cast<uint8_t>(button);
	return (mouseState_.rgbButtons[idx] & 0x80) != 0;
}

bool Input::IsMouseButtonTriggered(MouseButton button) const {
	uint8_t idx = static_cast<uint8_t>(button);
	return (mouseState_.rgbButtons[idx] & 0x80) != 0
		&& (preMouseState_.rgbButtons[idx] & 0x80) == 0;
}

bool Input::IsMouseButtonReleased(MouseButton button) const {
	uint8_t idx = static_cast<uint8_t>(button);
	return (mouseState_.rgbButtons[idx] & 0x80) == 0
		&& (preMouseState_.rgbButtons[idx] & 0x80) != 0;
}