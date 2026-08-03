#include "HitboxDebugRenderer.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include <cassert>

namespace EGGEngine {

    void HitboxDebugRenderer::Initialize(size_t maxBoxCount, size_t maxColorSlots)
    {
        auto* dx = DirectXCommon::GetInstance();

        maxVertexCount_ = maxBoxCount * 24;

        vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * maxVertexCount_);
        vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));
        vertexResource_->SetName(L"HitboxDebugVertexBuffer");

        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = UINT(sizeof(VertexData) * maxVertexCount_);
        vertexBufferView_.StrideInBytes = sizeof(VertexData);

        // ---- マテリアルスロットを複数確保 ----
        materialSlots_.resize(maxColorSlots);
        for (auto& slot : materialSlots_)
        {
            slot.resource = dx->CreateBufferResource(sizeof(Material));
            slot.resource->Map(0, nullptr, reinterpret_cast<void**>(&slot.data));
            slot.resource->SetName(L"HitboxDebugMaterialBuffer");
            slot.data->color = { 1.0f, 1.0f, 1.0f, 1.0f };
            slot.data->enableLighting = false;
            slot.data->uvTransform = Matrix4x4::MakeIdentity();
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
                    Vector3& p = corners[e[i]];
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
        assert(vertexData_ && "Initialize() を先に呼んでください");
        assert(nextMaterialSlot_ < materialSlots_.size() && "マテリアルスロットが不足しています。maxColorSlotsを増やしてください");

        std::vector<VertexData> lines;
        lines.reserve(boxes.size() * 24);

        for (auto& box : boxes)
            AppendBoxLines(lines, box);

        size_t vertexCount = (std::min)(lines.size(), maxVertexCount_);
        if (vertexCount == 0)
            return;

        std::memcpy(vertexData_, lines.data(), sizeof(VertexData) * vertexCount);

        // ---- 呼び出しごとに別スロットを使う ----
        MaterialSlot& slot = materialSlots_[nextMaterialSlot_];
        slot.data->color = boxes.empty() ? Vector4(1, 1, 1, 1) : boxes.front().color;
        nextMaterialSlot_++;

        auto* dx = DirectXCommon::GetInstance();
        auto cmd = dx->GetCommandList();

        cmd->SetPipelineState(dx->GetLinePipelineState().Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
        cmd->SetGraphicsRootConstantBufferView(0, slot.resource->GetGPUVirtualAddress()); // ← ここが変わった
        cmd->SetGraphicsRootConstantBufferView(1, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, dummyTextureSrvHandleGPU_);
        cmd->SetGraphicsRootConstantBufferView(3, light.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(4, camera.GetConstBuffer()->GetGPUVirtualAddress());
        cmd->IASetVertexBuffers(0, 1, &vertexBufferView_);
        cmd->DrawInstanced(UINT(vertexCount), 1, 0, 0);

        cmd->SetPipelineState(dx->GetPipelineState().Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    void HitboxDebugRenderer::ResetFrame()
    {
        nextMaterialSlot_ = 0;
    }

} // namespace EGGEngine