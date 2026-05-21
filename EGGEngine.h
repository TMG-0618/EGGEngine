#pragma once
#include "WindowApp.h"
#include "DirectXCommon.h"
#include "Input.h"
#include "Audio.h"
#include "Camera.h"
#include "Model.h"
#include"WorldTransform.h"
#include "MyEngineTypes.h"
#include"Vector3.h"
#include"Matrix4x4.h"
#include"DebugCamera.h"
#include"Triangle.h"
#include"Tetrahedron.h"

namespace EGGEngine {

	/// <summary>全サブシステムを初期化する</summary>
	/// <param name="title">ウィンドウタイトル</param>
	/// <param name="width">クライアント幅  (省略: 1280)</param>
	/// <param name="height">クライアント高さ (省略: 720)</param>
	void Initialize(const wchar_t* title = L"MyEngine",
		int32_t width = kClientWidth,
		int32_t height = kClientHeight);

	/// <summary>
	/// Windowsメッセージ処理 + Input更新。
	/// アプリ終了要求があれば true を返す。
	/// </summary>
	bool ProcessMessage();

	/// <summary>全サブシステムを終了する</summary>
	void Finalize();


};