#pragma once
#include "WindowApp.h"
#include "DirectXCommon.h"
#include "Input.h"
#include "Audio.h"
#include "MyEngineTypes.h"

/// <summary>
/// エンジン全体のファサードクラス
///
/// GameScene からは MyEngine::Initialize() / Update() / BeginFrame() /
/// EndFrame() / Finalize() だけを呼べばよい。
/// 各サブシステムへのポインタはシングルトンゲッターで取得できる。
///
/// 想定する GameScene の骨格:
///
///   MyEngine engine;
///   engine.Initialize("My Game");
///
///   while (!engine.Update()) {        // ウィンドウが閉じられたら false
///       engine.BeginFrame();
///       // --- ゲーム更新 ---
///       camera.UpdateMatrix();
///       Model::PreDraw(engine.GetDXCommon());
///       model.Draw(transform, camera);
///       Model::PostDraw();
///       // ------------------
///       engine.EndFrame();
///   }
///   engine.Finalize();
/// </summary>
class MyEngine {
public:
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

	/// <summary>フレーム描画開始</summary>
	void BeginFrame();

	/// <summary>フレーム描画終了 (Present / Fence待機)</summary>
	void EndFrame();

	/// <summary>全サブシステムを終了する</summary>
	void Finalize();

	// -----------------------------------------------
	// サブシステムへのアクセサ
	// -----------------------------------------------
	WindowApp* GetWindow() { return &window_; }
	DirectXCommon* GetDXCommon() { return &dxCommon_; }
	Input* GetInput() { return &input_; }
	Audio* GetAudio() { return &audio_; }

private:
	WindowApp     window_;
	DirectXCommon dxCommon_;
	Input         input_;
	Audio         audio_;
};