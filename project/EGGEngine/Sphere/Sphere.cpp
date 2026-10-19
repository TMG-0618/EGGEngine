#include "Sphere.h"
#include "d3dx12.h"   // UpdateSubresources など(DirectXCommon.h からは外したので直接インクルード)
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include <cassert>
#include <cmath>

namespace EGGEngine {

    namespace {
        constexpr float kPi = 3.141592653589793f;
    }

    // ============================================================
    // Initialize
    // ============================================================
    void Sphere::Initialize()
    {
        auto* dx = DirectXCommon::GetInstance();

        // --- 頂点バッファ (インデックスは使わず6頂点/マスで三角形2枚を並べる) ---
        vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * kVertexCount);
        vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));
        vertexResource_->SetName(L"SphereVertexBuffer");

        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = sizeof(VertexData) * kVertexCount;
        vertexBufferView_.StrideInBytes = sizeof(VertexData);

        // --- 単位球 (半径1) の頂点位置・UVを計算してキャッシュしておく ---
        // θ: 緯度 (-π/2 ～ π/2) , φ: 経度 (0 ～ 2π)
        const float kLatEvery = kPi / float(kSubdivision);        // θ刻み幅
        const float kLonEvery = 2.0f * kPi / float(kSubdivision); // φ刻み幅

        for (uint32_t latIndex = 0; latIndex < kSubdivision; ++latIndex) {
            float theta = -kPi * 0.5f + kLatEvery * float(latIndex); // θ
            float thetaNext = theta + kLatEvery;                     // θ+θd

            for (uint32_t lonIndex = 0; lonIndex < kSubdivision; ++lonIndex) {
                float phi = kLonEvery * float(lonIndex); // φ
                float phiNext = phi + kLonEvery;         // φ+φd

                uint32_t start = (latIndex * kSubdivision + lonIndex) * 6;

                // 頂点 a, b, c, d (画像の式そのまま)
                Vector3 a = { std::cos(theta) * std::cos(phi),         std::sin(theta),     std::cos(theta) * std::sin(phi) };
                Vector3 b = { std::cos(thetaNext) * std::cos(phi),     std::sin(thetaNext), std::cos(thetaNext) * std::sin(phi) };
                Vector3 c = { std::cos(theta) * std::cos(phiNext),     std::sin(theta),     std::cos(theta) * std::sin(phiNext) };
                Vector3 d = { std::cos(thetaNext) * std::cos(phiNext), std::sin(thetaNext), std::cos(thetaNext) * std::sin(phiNext) };

                // UV (vは上に行くほど0に近づくようにする)
                float u0 = float(lonIndex) / float(kSubdivision);
                float u1 = float(lonIndex + 1) / float(kSubdivision);
                float v0 = 1.0f - float(latIndex) / float(kSubdivision);
                float v1 = 1.0f - float(latIndex + 1) / float(kSubdivision);

                // 三角形1: a,b,c  三角形2: c,b,d (辺 b-c を共有)
                unitDirections_[start + 0] = a; texcoords_[start + 0] = { u0, v0 };
                unitDirections_[start + 1] = b; texcoords_[start + 1] = { u0, v1 };
                unitDirections_[start + 2] = c; texcoords_[start + 2] = { u1, v0 };
                unitDirections_[start + 3] = c; texcoords_[start + 3] = { u1, v0 };
                unitDirections_[start + 4] = b; texcoords_[start + 4] = { u0, v1 };
                unitDirections_[start + 5] = d; texcoords_[start + 5] = { u1, v1 };
            }
        }

        // --- マテリアル定数バッファ ---
        materialResource_ = dx->CreateBufferResource(sizeof(Material));
        materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
        materialResource_->SetName(L"SphereMaterialBuffer");
        materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
        materialData_->enableLighting = true;
        materialData_->uvTransform = Matrix4x4::MakeIdentity();
        materialData_->shininess = 0.0f;
        materialData_->specularColor = { 1.0f, 1.0f, 1.0f };

        // --- ダミーテクスチャ (白 1x1、textureHandle省略時に使う) ---
        InitializeDummyTexture();

        // 半径未反映の状態にしておき、最初の Draw() で必ず頂点を書き込ませる
        lastRadius_ = -1.0f;
    }

    // ============================================================
    // InitializeDummyTexture
    // ============================================================
    void Sphere::InitializeDummyTexture()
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
            D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,
            IID_PPV_ARGS(&dummyTextureResource_));
        assert(SUCCEEDED(hr));

        // --- UPLOAD ヒープに白ピクセルデータを用意 ---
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

        // 白ピクセル (R=255, G=255, B=255, A=255)
        uint8_t whitePixel[4] = { 255, 255, 255, 255 };
        D3D12_SUBRESOURCE_DATA subresource{};
        subresource.pData = whitePixel;
        subresource.RowPitch = 4;
        subresource.SlicePitch = 4;

        auto cmd = dx->GetCommandList();
        UpdateSubresources(cmd.Get(), dummyTextureResource_.Get(), uploadResource.Get(),
            0, 0, 1, &subresource);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = dummyTextureResource_.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);

        // GPUに即時実行させて完了を待つ (uploadResourceの生存を保証)
        dx->ExecuteCommandsImmediately();

        // --- SRVを登録 ---
        dummyTextureSrvHandleGPU_ = dx->AllocateSRV(
            dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);
    }

    // ============================================================
    // UpdateVertexPositions
    // ============================================================
    void Sphere::UpdateVertexPositions(float radius)
    {
        for (uint32_t i = 0; i < kVertexCount; ++i) {
            const Vector3& dir = unitDirections_[i];
            vertexData_[i].position = { dir.x * radius, dir.y * radius, dir.z * radius, 1.0f };
            vertexData_[i].normal = dir; // 単位球の方向 = そのまま法線
            vertexData_[i].texcoord = texcoords_[i];
        }
        lastRadius_ = radius;
    }

    // ============================================================
    // Draw
    // ============================================================
    void Sphere::Draw(
        const WorldTransform& worldTransform,
        float                   radius,
        const Vector4& color,
        const Camera& camera,
        const Light& light,
        uint32_t                textureHandle)
    {
        assert(vertexData_ && "Initialize() を先に呼んでください");

        // 半径が変わった時だけ頂点バッファを再計算する (毎フレーム全頂点書き換えを避ける)
        if (radius != lastRadius_) {
            UpdateVertexPositions(radius);
        }

        SetColor(color);

        // textureHandle 省略時 (kInvalidTextureHandle) は白1x1のダミーテクスチャを使う
        D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU =
            (textureHandle == kInvalidTextureHandle)
            ? dummyTextureSrvHandleGPU_
            : TextureManager::GetInstance()->GetGPUSRVHandle(textureHandle);

        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // 前の描画 (パーティクルなど) が別のルートシグネチャを残していても大丈夫なように、自分でセットする
        cmd->SetGraphicsRootSignature(DirectXCommon::GetInstance()->GetObject3DPipeline().rootSignature.Get());
        cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(1, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU);
        cmd->SetGraphicsRootConstantBufferView(3, light.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(5, camera.GetConstBuffer()->GetGPUVirtualAddress());   // PS b2: Camera (鏡面反射用のカメラ位置)
        cmd->IASetVertexBuffers(0, 1, &vertexBufferView_);
        cmd->DrawInstanced(kVertexCount, 1, 0, 0);
    }

    // ============================================================
    // SetColor
    // ============================================================
    void Sphere::SetColor(const Vector4& color)
    {
        assert(materialData_ && "Initialize() を先に呼んでください");
        materialData_->color = color;
    }

} // namespace EGGEngine