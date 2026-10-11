#include "Object3d.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/ModelManager/ModelManager.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"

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

	Object3d::~Object3d() {
		if (materialResource_) materialResource_->Unmap(0, nullptr);
	}

	void Object3d::Initialize() {
		worldTransform_.Initialize();

		// オブジェクトごとのマテリアル (色・UV を上書きしたときに使う)
		materialResource_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(Material));
		materialResource_->SetName(L"Object3dMaterialConstBuffer");
		materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
		*materialData_ = Material{};
		materialData_->uvTransform = Matrix4x4::MakeIdentity();
	}

	void Object3d::Update() {
		// スケール・回転・平行移動 (と親) からワールド行列を作り、定数バッファへ転送する
		worldTransform_.TransferMatrix();
	}

	// ============================================================
	// Draw
	//   色も UV も上書きしていなければモデルのマテリアルで、
	//   どちらかを上書きしていればこのオブジェクトのマテリアルで描く
	// ============================================================
	void Object3d::Draw(const Camera& camera, const Light& light) {
		if (!model_) return;
		if (HasOwnMaterial() && materialData_) {
			UpdateMaterial();
			model_->DrawWithMaterial(worldTransform_, camera, light, materialResource_->GetGPUVirtualAddress());
		} else {
			model_->Draw(worldTransform_, camera, light);
		}
	}

	void Object3d::Draw(const Camera& camera, const Light& light, uint32_t textureHandle) {
		if (!model_) return;
		if (HasOwnMaterial() && materialData_) {
			UpdateMaterial();
			model_->DrawWithMaterial(worldTransform_, camera, light, materialResource_->GetGPUVirtualAddress(), textureHandle);
		} else {
			model_->DrawWithTexture(worldTransform_, camera, light, textureHandle);
		}
	}

	// ============================================================
	// マテリアル
	// ============================================================
	void Object3d::SetUVTransform(const Vector2& scale, float rotate, const Vector2& translate) {
		uvTransform_ = Matrix4x4::MakeAffinMatrix(
			{ scale.x, scale.y, 1.0f },
			{ 0.0f, 0.0f, rotate },
			{ translate.x, translate.y, 0.0f });
		hasUVTransform_ = true;
	}

	Vector4 Object3d::GetColor() const {
		if (hasColor_) return color_;
		const Material* modelMaterial = model_ ? model_->GetMaterial() : nullptr;
		return modelMaterial ? modelMaterial->color : Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
	}

	void Object3d::UpdateMaterial() {
		// まずモデルのマテリアルを丸ごと写す (ライティング設定や、上書きしていない項目はモデルの値)
		const Material* modelMaterial = model_ ? model_->GetMaterial() : nullptr;
		if (modelMaterial) {
			*materialData_ = *modelMaterial;
		}
		// 上書きした項目だけ差し替える
		if (hasColor_) materialData_->color = color_;
		if (hasUVTransform_) materialData_->uvTransform = uvTransform_;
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
