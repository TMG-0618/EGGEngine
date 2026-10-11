#include "Object3d.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/ModelManager/ModelManager.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"

namespace EGGEngine {

	// ============================================================
	// Create ― new + Initialize + モデル設定をまとめて行う
	// ============================================================
	std::unique_ptr<Object3d> Object3d::Create(Model* model) {
		std::unique_ptr<Object3d> object = std::make_unique<Object3d>();
		object->Initialize();
		object->SetModel(model);
		return object;
	}

	std::unique_ptr<Object3d> Object3d::Create(const std::string& filename, const std::string& directoryPath) {
		return Create(ModelManager::Load(filename, directoryPath));
	}

	void Object3d::Initialize() {
		worldTransform_.Initialize();
	}

	void Object3d::Update() {
		// スケール・回転・平行移動 (と親) からワールド行列を作り、定数バッファへ転送する
		worldTransform_.TransferMatrix();
	}

	// ============================================================
	// Draw
	// ============================================================
	void Object3d::Draw(const Camera& camera, const Light& light) {
		if (!model_) return;
		model_->Draw(worldTransform_, camera, light);
	}

	void Object3d::Draw(const Camera& camera, const Light& light, uint32_t textureHandle) {
		if (!model_) return;
		model_->DrawWithTexture(worldTransform_, camera, light, textureHandle);
	}

	void Object3d::SetModel(const std::string& filename, const std::string& directoryPath) {
		model_ = ModelManager::Load(filename, directoryPath);
	}

	Vector3 Object3d::GetWorldPosition() const {
		// 行ベクトル × 行列 の並びなので、平行移動は 4 行目に入っている
		const Matrix4x4& m = worldTransform_.matWorld_;
		return { m.m[3][0], m.m[3][1], m.m[3][2] };
	}

} // namespace EGGEngine
