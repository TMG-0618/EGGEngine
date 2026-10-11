#pragma once
#include <wrl.h>
#include <d3d12.h>
#include <vector>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Light/Light.h"

namespace EGGEngine {

    class Camera;
    class WorldTransform;

    struct HitboxDebugBox
    {
        Vector3 min;
        Vector3 max;
        Vector4 color;
        bool oriented = false;
        Vector3 center{ 0.0f, 0.0f, 0.0f };
        Vector3 axisX{ 1.0f, 0.0f, 0.0f };
        Vector3 axisY{ 0.0f, 1.0f, 0.0f };
        Vector3 axisZ{ 0.0f, 0.0f, 1.0f };
    };

    class HitboxDebugRenderer
    {
    public:
        HitboxDebugRenderer() = default;
        ~HitboxDebugRenderer();

        void Initialize(size_t maxBoxCount = 32, size_t maxDrawCallsPerFrame = 8); // ← 引数名変更

        void Draw(
            const WorldTransform& worldTransform,
            const std::vector<HitboxDebugBox>& boxes,
            const Camera& camera,
            const Light& light);

        void ResetFrame();

    private:
        void InitializeDummyTexture();

        // ---- 頂点バッファもスロット化 ----
        struct DrawSlot
        {
            Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource;
            D3D12_VERTEX_BUFFER_VIEW               vertexBufferView = {};
            VertexData* vertexData = nullptr;

            Microsoft::WRL::ComPtr<ID3D12Resource> materialResource;
            Material* materialData = nullptr;
        };
        std::vector<DrawSlot> slots_;
        size_t nextSlot_ = 0;
        size_t maxVertexCountPerSlot_ = 0;

        Microsoft::WRL::ComPtr<ID3D12Resource> dummyTextureResource_;
        D3D12_GPU_DESCRIPTOR_HANDLE            dummyTextureSrvHandleGPU_ = {};
    };

} // namespace EGGEngine
