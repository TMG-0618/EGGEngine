#pragma once
#include"EGGEngine/Camera/Camera.h"
#include"EGGEngine/WorldTransform/WorldTransform.h"
#include"EGGEngine/Math/Vector/Vector3/Vector3.h"

namespace EGGEngine {

	class RailCameraController {

	public:

		RailCameraController() = default;
		~RailCameraController() = default;

		void Initialize(Vector3 worldPos, Vector3 rotateRadian);
		void Update();

		const Camera& GetCamera() const { return camera_; }
		const WorldTransform& GetWorldTransform() { return worldTransform_; }

	private:

		EGGEngine::WorldTransform worldTransform_;
		EGGEngine::Camera camera_;

	};
}