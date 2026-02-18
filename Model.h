#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <vector>
#include "Vector4.h"

class Model {
public:
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    // 初期化：頂点リソースの作成とデータの書き込み
    void Initialize(ID3D12Device* device);

    // 描画：コマンドリストにVBVをセットして描画命令を出す
    void Draw(ID3D12GraphicsCommandList* commandList);

    ID3D12Resource* CreateBufferResource(ID3D12Device* device, size_t sizeInBytes);

    ID3D12Resource* GetMaterialResource() { return materialResource_; }

private:
    ID3D12Resource* materialResource_;

    Vector4* materialData_;
    ID3D12Resource* vertexResource_;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
};

