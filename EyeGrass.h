#pragma once
#include"EGGEngine/Core/EGGEngine.h"
#include<d3d12.h>
#include<wrl.h>

class EyeGrass {

public:

	enum class Mode {
		Independence,      // 独立（位置・回転を手動で設定）
		FollowCamera,      // 通常カメラに追従
		FollowDebugCamera, // デバッグカメラに追従
	};

private:

	EGGEngine::Camera* camera_ = nullptr;
	EGGEngine::DebugCamera* debugCamera_ = nullptr;
	EGGEngine::Model* model_ = nullptr;
	EGGEngine::WorldTransform worldTransform_;
	DirectionalLight          light_;

	Mode mode_ = Mode::Independence;

	const float kWidth_ = 0.2f;
	const float kHeight_ = 0.1f;

	// ステンシルに使う変数
	Microsoft::WRL::ComPtr<ID3D12RootSignature> stencilRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> stencilPipeLineState_;

public:

	EyeGrass();
	~EyeGrass();

	void Initialize(
		EGGEngine::Camera* camera,
		EGGEngine::DebugCamera* debugCamera,
		EGGEngine::Model* model,
		DirectionalLight        light,
		Vector3                 position);

	void Update();
	void Draw();

	// ゲッター/セッター
	const EGGEngine::WorldTransform& GetWorldTransform() const { return worldTransform_; }
	void SetPosition(const Vector3 position) { worldTransform_.translate_ = position; }
	void SetRotation(const Vector3 rotation) { worldTransform_.rotate_ = rotation; }
	void SetMode(Mode mode) { mode_ = mode; }
	Mode GetMode() const { return mode_; }

	// ステンシル書き込み専用のパイプライン作成用
	void CreateStencilPipeline();
	void DrawStencil();
};