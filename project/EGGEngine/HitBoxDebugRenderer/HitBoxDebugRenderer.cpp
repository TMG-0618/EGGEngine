#include "HitboxDebugRenderer.h"
#include "d3dx12.h"   // UpdateSubresources など(DirectXCommon.h からは外したので直接インクルード)
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include <cassert>

namespace EGGEngine {

    HitboxDebugRenderer::~HitboxDebugRenderer()
    {
        for (auto& slot : slots_)
        {
            if (slot.vertexResource) slot.vertexResource->Unmap(0, nullptr);
            if (slot.materialResource) slot.materialResource->Unmap(0, nullptr);
        }
    }

    void HitboxDebugRenderer::Initialize(size_t maxBoxCount, size_t maxDrawCallsPerFrame)
    {
        auto* dx = DirectXCommon::GetInstance();

        maxVertexCountPerSlot_ = maxBoxCount * 24;

        slots_.resize(maxDrawCallsPerFrame);
        for (auto& slot : slots_)
        {
            slot.vertexResource = dx->CreateBufferResource(sizeof(VertexData) * maxVertexCountPerSlot_);
            slot.vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&slot.vertexData));
            slot.vertexResource->SetName(L"HitboxDebugVertexBuffer");

            slot.vertexBufferView.BufferLocation = slot.vertexResource->GetGPUVirtualAddress();
            slot.vertexBufferView.SizeInBytes = UINT(sizeof(VertexData) * maxVertexCountPerSlot_);
            slot.vertexBufferView.StrideInBytes = sizeof(VertexData);

            slot.materialResource = dx->CreateBufferResource(sizeof(Material));
            slot.materialResource->Map(0, nullptr, reinterpret_cast<void**>(&slot.materialData));
            slot.materialResource->SetName(L"HitboxDebugMaterialBuffer");
            slot.materialData->color = { 1.0f, 1.0f, 1.0f, 1.0f };
            slot.materialData->enableLighting = false;
            slot.materialData->uvTransform = Matrix4x4::MakeIdentity();
        }

        InitializeDummyTexture();
    }

    void HitboxDebugRenderer::InitializeDummyTexture()
    {
        // Triangle::InitializeDummyTexture() と全く同じ内容。
        // 白1x1テクスチャを作ってSRV登録するだけなので、そのままコピーして構いません。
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
            &defaultHeap, D3D12_HEAP_FLAG_NONE, &texDesc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
            IID_PPV_ARGS(&dummyTextureResource_));
        assert(SUCCEEDED(hr));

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
            &uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            IID_PPV_ARGS(&uploadResource));
        assert(SUCCEEDED(hr));

        uint8_t whitePixel[4] = { 255, 255, 255, 255 };
        D3D12_SUBRESOURCE_DATA subresource{};
        subresource.pData = whitePixel;
        subresource.RowPitch = 4;
        subresource.SlicePitch = 4;

        auto cmd = dx->GetCommandList();
        UpdateSubresources(cmd.Get(), dummyTextureResource_.Get(), uploadResource.Get(), 0, 0, 1, &subresource);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = dummyTextureResource_.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        cmd->ResourceBarrier(1, &barrier);

        dx->ExecuteCommandsImmediately();

        dummyTextureSrvHandleGPU_ = dx->AllocateSRV(dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);
    }

    namespace
    {
        // AABB1個から12辺(24頂点)を生成し、outに追加する
        void AppendBoxLines(std::vector<VertexData>& out, const HitboxDebugBox& box)
        {
            const Vector3& mn = box.min;
            const Vector3& mx = box.max;

            // 8頂点
            Vector3 corners[8] = {
                { mn.x, mn.y, mn.z }, { mx.x, mn.y, mn.z },
                { mx.x, mx.y, mn.z }, { mn.x, mx.y, mn.z },
                { mn.x, mn.y, mx.z }, { mx.x, mn.y, mx.z },
                { mx.x, mx.y, mx.z }, { mn.x, mx.y, mx.z },
            };

            // 12辺（各辺は2頂点のインデックスペア）
            static const int edges[12][2] = {
                {0,1},{1,2},{2,3},{3,0}, // 手前の面
                {4,5},{5,6},{6,7},{7,4}, // 奥の面
                {0,4},{1,5},{2,6},{3,7}, // 手前と奥をつなぐ辺
            };

            for (auto& e : edges)
            {
                for (int i = 0; i < 2; i++)
                {
                    VertexData v{};
                    Vector3 p = corners[e[i]];
                    if (box.oriented) {
                        p = box.center + box.axisX * p.x + box.axisY * p.y + box.axisZ * p.z;
                    }
                    v.position = { p.x, p.y, p.z, 1.0f };
                    v.texcoord = { 0.0f, 0.0f };
                    v.normal = { 0.0f, 0.0f, -1.0f };
                    out.push_back(v);
                }
            }
        }
    }

    void HitboxDebugRenderer::Draw(
        const WorldTransform& worldTransform,
        const std::vector<HitboxDebugBox>& boxes,
        const Camera& camera,
        const Light& light)
    {
        assert(nextSlot_ < slots_.size() && "描画回数がmaxDrawCallsPerFrameを超えています。Initialize()の引数を増やしてください");

        std::vector<VertexData> lines;
        lines.reserve(boxes.size() * 24);

        for (auto& box : boxes)
            AppendBoxLines(lines, box);

        size_t vertexCount = (std::min)(lines.size(), maxVertexCountPerSlot_);
        if (vertexCount == 0)
            return;

        DrawSlot& slot = slots_[nextSlot_];
        nextSlot_++;

        std::memcpy(slot.vertexData, lines.data(), sizeof(VertexData) * vertexCount);
        slot.materialData->color = boxes.empty() ? Vector4(1, 1, 1, 1) : boxes.front().color;

        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();

        // ★ 追加: LinePipelineはObject3D用RootSignatureを共用しているため、明示的にセットする
        cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
        cmd->SetPipelineState(dx->GetLinePipelineState().Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
        cmd->SetGraphicsRootConstantBufferView(0, slot.materialResource->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(1, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, dummyTextureSrvHandleGPU_);
        cmd->SetGraphicsRootConstantBufferView(3, light.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(5, camera.GetConstBuffer()->GetGPUVirtualAddress());   // PS b2: Camera (鏡面反射用のカメラ位置)
        cmd->IASetVertexBuffers(0, 1, &slot.vertexBufferView);
        cmd->DrawInstanced(UINT(vertexCount), 1, 0, 0);

        cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get()); // ← 変更
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    void HitboxDebugRenderer::ResetFrame()
    {
        nextSlot_ = 0;
    }

} // namespace EGGEngine
