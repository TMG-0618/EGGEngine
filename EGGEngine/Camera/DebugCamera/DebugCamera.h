#pragma once
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

    class DebugCamera {
    public:
        DebugCamera() = default;
        ~DebugCamera() = default;

        void Initialize();
        void Update();

        void MovePosition(const Vector2& delta);

        // KamataEngine版に合わせて Camera& を返す
        const Camera& GetCamera() const { return camera_; }

    private:
        float     distance_ = 50.0f;
        Vector3   translation_ = { 0, 0, -50 };
        Matrix4x4 matRot_;

        Camera camera_;
    };

} // namespace EGGEngine