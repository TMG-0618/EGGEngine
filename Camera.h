#pragma once
#include "MyEngineTypes.h"
#include "Matrix4x4.h"
namespace EGGEngine {
	/// <summary>
	/// カメラクラス
	/// ゲーム側では CameraController を別途作り、このクラスのパラメータを操作する。
	/// </summary>
	class Camera {
	public:
		// -----------------------------------------------
		// public パラメータ (ゲームから自由に書き換える)
		// -----------------------------------------------
		Vector3 rotate = { 0.0f, 0.0f, 0.0f };
		Vector3 translate = { 0.0f, 0.0f, -10.0f };

		float fovY = 0.45f;  // 垂直視野角 (rad)
		float nearZ = 0.1f;
		float farZ = 100.0f;
		float aspectRatio = 16.0f / 9.0f; // Initialize() で画面比率に合わせる

		// -----------------------------------------------
		// 行列 (UpdateMatrix() 後に有効)
		// -----------------------------------------------
		Matrix4x4 viewMatrix = {};
		Matrix4x4 projectionMatrix = {};
		Matrix4x4 viewProjectionMatrix = {};

		// -----------------------------------------------
		// 関数
		// -----------------------------------------------

		/// <summary>初期化 (アスペクト比を設定する)</summary>
		void Initialize();

		/// <summary>
		/// rotate / translate からビュー・プロジェクション行列を再計算する。
		/// 毎フレーム Update の先頭で呼ぶ。
		/// </summary>
		void UpdateMatrix();

		// ゲッター (行列だけ欲しい場合)
		const Matrix4x4& GetViewMatrix()           const { return viewMatrix; }
		const Matrix4x4& GetProjectionMatrix()     const { return projectionMatrix; }
		const Matrix4x4& GetViewProjectionMatrix() const { return viewProjectionMatrix; }
	};

}