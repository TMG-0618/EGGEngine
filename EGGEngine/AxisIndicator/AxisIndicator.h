#pragma once
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include"EGGEngine/Light/Light.h"
#include <memory>
#include <string>

namespace EGGEngine {

    class AxisIndicator {
    public:
        static AxisIndicator* GetInstance() {
            static AxisIndicator instance;
            return &instance;
        }

        static void SetTargetCamera(const Camera* camera) {
            GetInstance()->targetCamera_ = camera;
        }
        static void SetVisible(bool val) {
            GetInstance()->isVisible_ = val;
        }

        void Initialize();
        void Update();
        void Draw();

        void Finalize() {
            worldTransform_.Reset();
            camera_.Reset();
            if (model_) {
                model_.reset();
            }
        }

    private:
        AxisIndicator() = default;
        ~AxisIndicator() = default;
        AxisIndicator(const AxisIndicator&) = delete;
        AxisIndicator& operator=(const AxisIndicator&) = delete;

        DirectXCommon* dxc_ = nullptr;
        std::unique_ptr<Model> model_;
        Camera camera_;
        WorldTransform worldTransform_;
        Light light_;
        const Camera* targetCamera_ = nullptr;
        bool isVisible_ = false;
    };

} // namespace EGGEngine