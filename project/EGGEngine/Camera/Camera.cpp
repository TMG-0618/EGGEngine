#include "Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <algorithm>
#include <cassert>
#include <cstring>

namespace EGGEngine {

	void Camera::Initialize() {
		UpdateMatrix();
		CreateConstBuffer();
		Map();
		TransferMatrix();
	}

	void Camera::CreateConstBuffer() {
		constBuffer_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(ConstBufferDataCamera));
		constBuffer_->SetName(L"CameraConstBuffer");
	}

	void Camera::Map() {
		constBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&constMap_));
	}

	void Camera::UpdateMatrix() {
		// カメラのワールド行列からビュー行列を求める
		Matrix4x4 cameraWorldMatrix = Matrix4x4::MakeAffinMatrix(
			{ 1.0f, 1.0f, 1.0f },
			rotate,
			translate);

		viewMatrix = Matrix4x4::Inverse(cameraWorldMatrix);
		projectionMatrix = ApplyScreenCenter(
			Matrix4x4::MakePerspectiveFovMatrix(fovY, aspectRatio, nearZ, farZ), screenCenter);
		viewProjectionMatrix = Matrix4x4::Multiply(viewMatrix, projectionMatrix);
	}

	Matrix4x4 Camera::ApplyScreenCenter(const Matrix4x4& projection, const Vector2& center) {
		// 画面の位置(0〜1、y は下向き) → 正規化デバイス座標(-1〜1、y は上向き)でのずらし量
		const float shiftX = (center.x - 0.5f) * 2.0f;
		const float shiftY = (0.5f - center.y) * 2.0f;
		if (shiftX == 0.0f && shiftY == 0.0f) return projection;

		// 割る前の座標(clip)の x, y に「w × ずらし量」を足す → w で割った後に、ちょうどずらし量だけ動く。
		// (行ベクトル × 行列 なので、x 列(0) / y 列(1) に、w 列(3) × ずらし量を足す。透視でも平行投影でも同じ)
		Matrix4x4 result = projection;
		for (int row = 0; row < 4; ++row) {
			result.m[row][0] += projection.m[row][3] * shiftX;
			result.m[row][1] += projection.m[row][3] * shiftY;
		}
		return result;
	}

	Vector3 Camera::GetWorldPosition() const {
		// ビュー行列の逆行列 = カメラのワールド行列。その平行移動成分がカメラの位置
		const Matrix4x4 cameraWorld = Matrix4x4::Inverse(viewMatrix);
		return Vector3{ cameraWorld.m[3][0], cameraWorld.m[3][1], cameraWorld.m[3][2] };
	}

	void Camera::TransferMatrix() {

		viewProjectionMatrix = Matrix4x4::Multiply(viewMatrix, projectionMatrix);

		assert(constMap_);
		constMap_->viewProjection = viewProjectionMatrix;
		constMap_->worldPosition = GetWorldPosition();
		constMap_->occlusion = occlusion;
		constMap_->weather = weather;
		// 水たまりは使っている数の分だけ送る (最大で 6KB あるので、無いときは数だけ)
		constMap_->puddles.count = puddles.count;
		if (puddles.count > 0) {
			std::memcpy(constMap_->puddles.puddles, puddles.puddles, sizeof(PuddleGpu) * (std::min)(puddles.count, PuddleSetGpu::kMaxPuddles));
		}

	}

}