#pragma once
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"
#include"EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

	class DebugCamera
	{
	public:

		DebugCamera() = default;
		~DebugCamera() = default;

		void Initialize();

		void Update();

		Matrix4x4 GetViewMatrix() const { return viewMatrix_; }
		Matrix4x4 GetProjectionMatrix() const { return projectionMatrix_; }

	private:
		float     distance_ = 50.0f;

		Vector3 translation_ = { 0,0,-50 };
		Matrix4x4 matRot_;

		Matrix4x4 viewMatrix_ = {};

		Matrix4x4 projectionMatrix_ = {};

	};

}
