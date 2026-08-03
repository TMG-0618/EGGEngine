#pragma once
#include <wrl.h>
#include <d3d12.h>
#include <vector>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Light/Light.h"

namespace EGGEngine {

    class Camera;
    class WorldTransform;

    // ワイヤーフレームAABB1個分の入力データ
    struct HitboxDebugBox
    {
        Vector3 min;
        Vector3 max;
        Vector4 color;
    };

    class HitboxDebugRenderer
    {
    public:
        void Initialize(size_t maxBoxCount = 32, size_t maxColorSlots = 4); // ← 引数追加

        void Draw(
            const WorldTransform& worldTransform,
            const std::vector<HitboxDebugBox>& boxes,
            const Camera& camera,
            const Light& light);

    private:
        Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
        D3D12_VERTEX_BUFFER_VIEW               vertexBufferView_ = {};
        VertexData* vertexData_ = nullptr;
        size_t maxVertexCount_ = 0;

        // ---- マテリアルを複数持つように変更 ----
        struct MaterialSlot
        {
            Microsoft::WRL::ComPtr<ID3D12Resource> resource;
            Material* data = nullptr;
        };
        std::vector<MaterialSlot> materialSlots_;
        size_t nextMaterialSlot_ = 0; // 毎フレーム0に戻す

        Microsoft::WRL::ComPtr<ID3D12Resource> dummyTextureResource_;
        D3D12_GPU_DESCRIPTOR_HANDLE            dummyTextureSrvHandleGPU_ = {};

        void InitializeDummyTexture();

    public:
        void ResetFrame(); // 毎フレーム最初に呼ぶ。マテリアルスロットの使用位置をリセット
    };

} // namespace EGGEngine