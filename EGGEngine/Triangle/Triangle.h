#pragma once
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {

    class Camera;
    class WorldTransform;

    class Triangle {
    public:
        Triangle() = default;
        ~Triangle() {
            if (vertexResource_)   vertexResource_->Unmap(0, nullptr);
            if (materialResource_) materialResource_->Unmap(0, nullptr);
            if (lightResource_)    lightResource_->Unmap(0, nullptr);
        }

        /// <summary>GPUリソースを初期化する</summary>
        void Initialize();

        /// <summary>
        /// 三角形描画
        /// </summary>
        /// <param name="p0">左下</param>
        /// <param name="p1">上</param>
        /// <param name="p2">右下</param>
        /// <param name="camera"></param>
        /// <param name="light"></param>
        void Draw(
            const WorldTransform& worldTransform,
            const Vector3& p0,
            const Vector3& p1,
            const Vector3& p2,
            const Camera& camera,
            const DirectionalLight& light = {});

        /// <summary>頂点カラーを設定する</summary>
        void SetColor(const Vector4& color);

    private:
        // --- 頂点バッファ ---
        Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
        D3D12_VERTEX_BUFFER_VIEW               vertexBufferView_ = {};
        VertexData* vertexData_ = nullptr;

        // --- マテリアル定数バッファ ---
        Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
        Material* materialData_ = nullptr;

        // --- 平行光源定数バッファ ---
        Microsoft::WRL::ComPtr<ID3D12Resource> lightResource_;
        DirectionalLight* lightData_ = nullptr;

        // --- ダミーテクスチャ (static をやめてインスタンスメンバに変更) ---
        // static にすると DirectXCommon::Finalize() より後に ComPtr が解放され
        // デバイス破棄済みのオブジェクトを解放しようとしてクラッシュする。
        Microsoft::WRL::ComPtr<ID3D12Resource> dummyTextureResource_;
        D3D12_GPU_DESCRIPTOR_HANDLE            dummyTextureSrvHandleGPU_ = {};

        void InitializeDummyTexture();
    };

} // namespace EGGEngine