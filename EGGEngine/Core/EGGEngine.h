#pragma once
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Audio/Audio.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Model/Model.h"
#include"EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Core/MyEngineTypes.h"
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include"EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include"EGGEngine/Camera/DebugCamera/DebugCamera.h"
#include"EGGEngine/Triangle/Triangle.h"
#include"EGGEngine/Tetrahedron/Tetrahedron.h"
#include"EGGEngine/Sprite/Sprite.h"
#include"EGGEngine/PostEffect/PostEffect.h"
#include"EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/AxisIndicator/AxisIndicator.h"
#include"EGGEngine/Collision/Collision.h"
#include"EGGEngine/Collision/Shape.h"

namespace EGGEngine {

	/// <summary>全サブシステムを初期化する</summary>
	/// <param name="title">ウィンドウタイトル</param>
	/// <param name="width">クライアント幅  (省略: 1280)</param>
	/// <param name="height">クライアント高さ (省略: 720)</param>
	void Initialize(const wchar_t* title = L"EGGEngine",
		int32_t width = kClientWidth,
		int32_t height = kClientHeight);

	/// <summary>
	/// Windowsメッセージ処理 + Input更新。
	/// アプリ終了要求があれば true を返す。
	/// </summary>
	bool Update();

	/// <summary>全サブシステムを終了する</summary>
	void Finalize();


};