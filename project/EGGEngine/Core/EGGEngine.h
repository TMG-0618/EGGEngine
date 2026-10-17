#pragma once
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/Audio/Audio.h"
#include "EGGEngine/Camera/CameraIncludeFile.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/ModelManager/ModelManager.h"
#include "EGGEngine/Object3d/Object3d.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/DebugLog/DebugLog.h"
#include"EGGEngine/Math/MathIncludeFile.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include "EGGEngine/Camera/DebugCamera/DebugCamera.h"
#include "EGGEngine/Triangle/Triangle.h"
#include "EGGEngine/Tetrahedron/Tetrahedron.h"
#include "EGGEngine/Sprite/Sprite.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/AxisIndicator/AxisIndicator.h"
#include "EGGEngine/ImGuiManager/ImGuiManager.h"
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/Editor/TileMapEditorWindow.h"
#include "EGGEngine/RenderTexture/RenderTexture.h"
#include "EGGEngine/Editor/Windows/GameViewWindow.h"
#include"EGGEngine/Renderer/Renderer.h"
#include"EGGEngine/SceneManager/SceneManager.h"
#include"EGGEngine/SceneManager/IScene.h"
#include"EGGEngine/Sphere/Sphere.h"
#include"EGGEngine/PostEffect/PostEffect.h"
#include"EGGEngine/TileMap/TileMap.h"
#include"EGGEngine/Time/Time.h"
#include "EGGEngine/Particle/Particle.h"
#include "EGGEngine/Particle/ModelParticle.h"
#include"EGGEngine/Core/Random.h"

namespace EGGEngine {

	/// <summary>全サブシステムを初期化する</summary>
	void Initialize(const wchar_t* title = L"EGGEngine",
		int32_t width = kClientWidth,
		int32_t height = kClientHeight);

	/// <summary>
	/// Windowsメッセージ処理 + Input更新 + ImGui新フレーム開始。
	/// アプリ終了要求があれば true を返す。
	/// </summary>
	bool Update();

	void Run();

	/// <summary>全サブシステムを終了する</summary>
	void Finalize();

	/// <summary>ImGuiManager のインスタンスを返す</summary>
	ImGuiManager& GetImGuiManager();

	/// <summary>ゲームビュー用 RenderTexture のインスタンスを返す</summary>
	RenderTexture& GetRenderTexture();

	Editor& GetEditor();

	void ToggleEditorVisible();
	bool IsEditorVisible();

	void RequestQuit();
};