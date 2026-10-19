#include "Triangle.h"
#include "d3dx12.h"   // UpdateSubresources など(DirectXCommon.h からは外したので直接インクルード)
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include"EGGEngine/Camera/Camera.h"
#include"EGGEngine/WorldTransform/WorldTransform.h"
#include <cassert>

namespace EGGEngine {

    // ============================================================
    // Initialize
    // ============================================================
    void Triangle::Initialize()
    {
        auto* dx = DirectXCommon::GetInstance();

        // --- 頂点バッファ (3頂点固定) ---
        vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * 3);
        vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));
		vertexResource_->SetName(L"TriangleVertexBuffer");

        for (int i = 0; i < 3; ++i) {
            vertexData_[i].position = { 0.0f, 0.0f, 0.0f, 1.0f };
            vertexData_[i].texcoord = { 0.0f, 0.0f };
            vertexData_[i].normal = { 0.0f, 0.0f, -1.0f };
        }

        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = sizeof(VertexData) * 3;
        vertexBufferView_.StrideInBytes = sizeof(VertexData);

        // --- マテリアル定数バッファ ---
        materialResource_ = dx->CreateBufferResource(sizeof(Material));
        materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
		materialResource_->SetName(L"TriangleMaterialBuffer");
        materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
        materialData_->enableLighting = true;
        materialData_->uvTransform = Matrix4x4::MakeIdentity();
        materialData_->shininess = 0.0f;
        materialData_->specularColor = { 1.0f, 1.0f, 1.0f };

        // --- ダミーテクスチャ (白 1x1) ---
        InitializeDummyTexture();
    }

    void Triangle::InitializeDummyTexture()
    {
        auto* dx = DirectXCommon::GetInstance();

        D3D12_HEAP_PROPERTIES defaultHeap{};
        defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC texDesc{};
        texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texDesc.Width = 1;
        texDesc.Height = 1;
        texDesc.DepthOrArraySize = 1;
        texDesc.MipLevels = 1;
        texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texDesc.SampleDesc.Count = 1;
        texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

        HRESULT hr = dx->GetDevice()->CreateCommittedResource(
            &defaultHeap,
            D3D12_HEAP_FLAG_NONE,
            &texDesc,
            D3D12_RESOURCE_STATE_COPY_DEST,   // コピー先として作成
            nullptr,
            IID_PPV_ARGS(&dummyTextureResource_));
        assert(SUCCEEDED(hr));

        // --- UPLOAD ヒープに白ピクセルデータを用意 ---
        // GetRequiredIntermediateSize で必要サイズを取得
        UINT64 uploadSize = 0;
        dx->GetDevice()->GetCopyableFootprints(&texDesc, 0, 1, 0, nullptr, nullptr, nullptr, &uploadSize);

        D3D12_HEAP_PROPERTIES uploadHeap{};
        uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

        D3D12_RESOURCE_DESC uploadDesc{};
        uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        uploadDesc.Width = uploadSize;
        uploadDesc.Height = 1;
        uploadDesc.DepthOrArraySize = 1;
        uploadDesc.MipLevels = 1;
        uploadDesc.SampleDesc.Count = 1;
        uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        Microsoft::WRL::ComPtr<ID3D12Resource> uploadResource;
        hr = dx->GetDevice()->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &uploadDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&uploadResource));
        assert(SUCCEEDED(hr));

        // 白ピクセル (R=255, G=255, B=255, A=255) を書き込む
        uint8_t whitePixel[4] = { 255, 255, 255, 255 };
        D3D12_SUBRESOURCE_DATA subresource{};
        subresource.pData = whitePixel;
        subresource.RowPitch = 4;
        subresource.SlicePitch = 4;

        // コマンドリストにコピーコマンドを積む
        auto cmd = dx->GetCommandList();
        UpdateSubresources(cmd.Get(), dummyTextureResource_.Get(), uploadResource.Get(),
            0, 0, 1, &subresource);

        // COPY_DEST → PIXEL_SHADER_RESOURCE にバリア
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = dummyTextureResource_.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);

        // GPU に即時実行させて完了を待つ (uploadResource の生存を保証)
        dx->ExecuteCommandsImmediately();
        // uploadResource はここでスコープを抜けて自動解放される

        // --- SRV を登録 ---
        dummyTextureSrvHandleGPU_ = dx->AllocateSRV(
            dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);
    }

    // ============================================================
    // Draw
    // ============================================================
    void Triangle::Draw(
        const WorldTransform& worldTransform,
        const Vector3& p0,
        const Vector3& p1,
        const Vector3& p2,
        const Camera& camera,
        const Light& light)
    {
        assert(vertexData_ && "Initialize() を先に呼んでください");

        // 頂点更新
        vertexData_[0].position = { p0.x, p0.y, p0.z, 1.0f };
        vertexData_[1].position = { p1.x, p1.y, p1.z, 1.0f };
        vertexData_[2].position = { p2.x, p2.y, p2.z, 1.0f };

        for (int i = 0; i < 3; ++i) {
            vertexData_[i].normal = { 0.0f, 0.0f, -1.0f };
        }


        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // 前の描画 (パーティクルなど) が別のルートシグネチャを残していても大丈夫なように、自分でセットする
        cmd->SetGraphicsRootSignature(DirectXCommon::GetInstance()->GetObject3DPipeline().rootSignature.Get());
        cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(1, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, dummyTextureSrvHandleGPU_);
        cmd->SetGraphicsRootConstantBufferView(3,light.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(5, camera.GetConstBuffer()->GetGPUVirtualAddress());   // PS b2: Camera (鏡面反射用のカメラ位置)
        cmd->IASetVertexBuffers(0, 1, &vertexBufferView_);
        cmd->DrawInstanced(3, 1, 0, 0);
    }

    // ============================================================
    // SetColor
    // ============================================================
    void Triangle::SetColor(const Vector4& color)
    {
        assert(materialData_ && "Initialize() を先に呼んでください");
        materialData_->color = color;
    }

} // namespace EGGEngine