#pragma once
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {

    class Camera;
    class WorldTransform;

    /// <summary>
    /// 正四面体の GPU リソース管理・描画クラス
    ///
    /// 使い方:
    ///   Tetrahedron tetra;
    ///   tetra.Initialize();
    ///
    ///   // 毎フレーム
    ///   tetra.Draw(worldTransform, camera, light);
    /// </summary>
    class Tetrahedron {
    public:
        Tetrahedron() = default;
        ~Tetrahedron() {
            if (vertexResource_)  vertexResource_->Unmap(0, nullptr);
            if (materialResource_) materialResource_->Unmap(0, nullptr);
            if (lightResource_)   lightResource_->Unmap(0, nullptr);
        }

        /// <summary>GPU リソースを初期化する。使用前に必ず呼ぶこと。</summary>
        void Initialize();

        /// <summary>
        /// 正四面体を描画する。
        /// BeginFrame() ～ EndFrame() の間で呼ぶ。
        /// </summary>
        void Draw(
            const WorldTransform& worldTransform,
            const Camera& camera,
            const DirectionalLight& light = {});

        /// <summary>マテリアルカラーを設定する (デフォルト白)</summary>
        void SetColor(const Vector4& color);

    private:
        // -------------------------------------------------------
        // 頂点 / インデックスバッファ
        // -------------------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
        D3D12_VERTEX_BUFFER_VIEW               vertexBufferView_ = {};
        VertexData* vertexData_ = nullptr;

        Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
        D3D12_INDEX_BUFFER_VIEW                indexBufferView_ = {};

        // -------------------------------------------------------
        // 定数バッファ
        // -------------------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
        Material* materialData_ = nullptr;

        Microsoft::WRL::ComPtr<ID3D12Resource> lightResource_;
        DirectionalLight* lightData_ = nullptr;

        // -------------------------------------------------------
        // ダミーテクスチャ (インスタンスメンバ)
        // static にすると DirectXCommon::Finalize() より後に ComPtr が解放され
        // デバイス破棄済みオブジェクトを解放しようとしてクラッシュするため非 static。
        // -------------------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> dummyTextureResource_;
        D3D12_GPU_DESCRIPTOR_HANDLE            dummyTextureSrvHandleGPU_ = {};

        void InitializeDummyTexture();

        // -------------------------------------------------------
        // 頂点 / インデックスデータ生成
        // -------------------------------------------------------
        void BuildGeometry();
    };

} // namespace EGGEngine