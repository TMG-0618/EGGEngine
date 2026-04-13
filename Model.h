#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <vector>
#include"Transform.h"
#include "Vector4.h"
#include"Matrix4x4.h"
class Model {
public:
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    // 初期化：頂点リソースの作成とデータの書き込み
    void Initialize(ID3D12Device* device);

    // 描画：コマンドリストにVBVをセットして描画命令を出す
    void Draw(ID3D12GraphicsCommandList* commandList);

    void RotationY(float rotationSpeed);

    ID3D12Resource* CreateBufferResource(ID3D12Device* device, size_t sizeInBytes);

    ID3D12Resource* GetMaterialResource() { return materialResource_; }
    ID3D12Resource* GetWvpResource() { return wvpResource_; }

private:
    ID3D12Resource* materialResource_;

    Vector4* materialData_;
    ID3D12Resource* vertexResource_;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

    ID3D12Resource* wvpResource_;
    Matrix4x4* wvpData = nullptr;

    Transform transform_;

    Transform cameraTransform_{ {1.0f,1.0f,1.0f},{0.0f,0.0f,0.0f},{0.0f,0.0f,-5.0f} };

    Matrix4x4 projectionMatrix_ = Matrix4x4::MakePerspectiveFovMatrix(0.45f, 1280.0f / 720.0f, 0.1f, 100.0f);
    Matrix4x4 worldMatrix_;
    Matrix4x4 cameraMatrix_;
    Matrix4x4 viewMatrix_;
    Matrix4x4 projectionMatrix_;
    Matrix4x4 worldViewPlojectionMatrix_;
};

