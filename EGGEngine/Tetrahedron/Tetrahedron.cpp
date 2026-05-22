#include "Tetrahedron.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"
#include "EGGEngine/Camera/Camera.h"
#include <cassert>
#include <cmath>

namespace EGGEngine {

    // ============================================================
    // 正四面体の頂点・インデックス定義
    //
    // 正四面体は 4 頂点、4 面 (三角形) で構成される。
    // インデックスバッファで 12 インデックス (4面 × 3頂点) を指定する。
    //
    // 各面ごとに法線が異なるため、頂点を面ごとに展開した
    // 12 頂点フラット構成にする。
    // (4 頂点共有だと法線を 1 つしか持てずライティングが壊れる)
    //
    // 頂点座標: 重心を原点、外接球半径 = 1 とした正四面体
    //   頂点0 (頂上)  : ( 0,      1,      0      )
    //   頂点1 (前)    : ( 0,     -1/3,    2√2/3  )
    //   頂点2 (右後)  : ( √6/3, -1/3,   -√2/3  )
    //   頂点3 (左後)  : (-√6/3, -1/3,   -√2/3  )
    //
    // 面と法線 (外向き):
    //   面0 (前面)   : v0, v1, v2 → 法線は3頂点の外積で計算
    //   面1 (左面)   : v0, v3, v1
    //   面2 (右面)   : v0, v2, v3
    //   面3 (底面)   : v1, v3, v2
    // ============================================================

    namespace {

        // 3D ベクトルの外積 (正規化なし)
        static Vector3 Cross(const Vector3& a, const Vector3& b) {
            return {
                a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x
            };
        }

        static Vector3 Normalize(const Vector3& v) {
            float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (len < 1e-6f) return { 0, 1, 0 };
            return { v.x / len, v.y / len, v.z / len };
        }

        static Vector3 Sub(const Vector3& a, const Vector3& b) {
            return { a.x - b.x, a.y - b.y, a.z - b.z };
        }

        // 外接球半径 = 1 の正四面体頂点座標
        static const float kSqrt2 = 1.41421356f;
        static const float kSqrt6 = 2.44948975f;

        static const Vector3 kBaseVerts[4] = {
            {  0.0f,          1.0f,         0.0f        },  // v0 頂上
            {  0.0f,         -1.0f / 3.0f,  2.0f * kSqrt2 / 3.0f },  // v1 前
            {  kSqrt6 / 3.0f, -1.0f / 3.0f, -kSqrt2 / 3.0f },  // v2 右後
            { -kSqrt6 / 3.0f, -1.0f / 3.0f, -kSqrt2 / 3.0f },  // v3 左後
        };

        // 4面 × 3頂点インデックス (左手座標系・時計回りが表面)
        static const int kFaces[4][3] = {
            { 0, 1, 2 },  // 前面
            { 0, 3, 1 },  // 左面
            { 0, 2, 3 },  // 右面
            { 1, 3, 2 },  // 底面
        };

    } // anonymous namespace

    // ============================================================
    // Initialize
    // ============================================================
    void Tetrahedron::Initialize()
    {
        auto* dx = DirectXCommon::GetInstance();

        // --- 頂点バッファ (12頂点: 4面 × 3頂点, 面ごとにフラット展開) ---
        vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * 12);
        vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = sizeof(VertexData) * 12;
        vertexBufferView_.StrideInBytes = sizeof(VertexData);

        // --- インデックスバッファ (12インデックス) ---
        indexResource_ = dx->CreateBufferResource(sizeof(uint16_t) * 12);
        uint16_t* indexData = nullptr;
        indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData));

        indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
        indexBufferView_.SizeInBytes = sizeof(uint16_t) * 12;
        indexBufferView_.Format = DXGI_FORMAT_R16_UINT;

        // 頂点と法線を面ごとに書き込む
        for (int face = 0; face < 4; ++face) {
            int i0 = kFaces[face][0];
            int i1 = kFaces[face][1];
            int i2 = kFaces[face][2];

            // 面の法線 = (v1-v0) × (v2-v0) を正規化
            Vector3 edge1 = Sub(kBaseVerts[i1], kBaseVerts[i0]);
            Vector3 edge2 = Sub(kBaseVerts[i2], kBaseVerts[i0]);
            Vector3 normal = Normalize(Cross(edge1, edge2));

            for (int v = 0; v < 3; ++v) {
                int vi = kFaces[face][v];
                int idx = face * 3 + v;
                vertexData_[idx].position = { kBaseVerts[vi].x, kBaseVerts[vi].y, kBaseVerts[vi].z, 1.0f };
                vertexData_[idx].texcoord = { 0.0f, 0.0f };
                vertexData_[idx].normal = normal;

                indexData[idx] = static_cast<uint16_t>(idx);
            }
        }

        indexResource_->Unmap(0, nullptr);

        // --- マテリアル定数バッファ ---
        materialResource_ = dx->CreateBufferResource(sizeof(Material));
        materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
        materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
        materialData_->enableLighting = true;
        materialData_->uvTransform = Matrix4x4::MakeIdentity();

        // --- WVP 定数バッファ ---
        wvpResource_ = dx->CreateBufferResource(sizeof(TransformationMatrix));
        wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
        wvpData_->WVP = Matrix4x4::MakeIdentity();
        wvpData_->World = Matrix4x4::MakeIdentity();

        // --- 平行光源定数バッファ ---
        lightResource_ = dx->CreateBufferResource(sizeof(DirectionalLight));
        lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
        *lightData_ = DirectionalLight{};

        // --- ダミーテクスチャ (白 1x1) ---
        InitializeDummyTexture();
    }

    // ============================================================
    // InitializeDummyTexture
    // Triangle::InitializeDummyTexture() と同じ方式。
    // DEFAULT ヒープに 1x1 Texture2D を作り、
    // UPLOAD ヒープ経由でコマンドリストにコピーコマンドを積んで即時実行する。
    // ============================================================
    void Tetrahedron::InitializeDummyTexture()
    {
        auto* dx = DirectXCommon::GetInstance();

        // --- DEFAULT ヒープに 1x1 Texture2D を作成 ---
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

        // GPU に即時実行させて完了を待つ (uploadResource の生存を保証)
        dx->ExecuteCommandsImmediately();
        // uploadResource はここでスコープを抜けて自動解放される

        dummyTextureSrvHandleGPU_ = dx->AllocateSRV(
            dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);
    }

    // ============================================================
    // Draw
    // ============================================================
    void Tetrahedron::Draw(
        const WorldTransform& worldTransform,
        const Camera& camera,
        const DirectionalLight& light)
    {
        assert(vertexData_ && "Initialize() を先に呼んでください");

        // WVP 更新
        wvpData_->World = worldTransform.matWorld_;
        wvpData_->WVP = Matrix4x4::Multiply(worldTransform.matWorld_, camera.GetViewProjectionMatrix());

        // 光源更新
        *lightData_ = light;

        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(1, wvpResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, dummyTextureSrvHandleGPU_);
        cmd->SetGraphicsRootConstantBufferView(3, lightResource_->GetGPUVirtualAddress());
        cmd->IASetVertexBuffers(0, 1, &vertexBufferView_);
        cmd->IASetIndexBuffer(&indexBufferView_);
        cmd->DrawIndexedInstanced(12, 1, 0, 0, 0);
    }

    // ============================================================
    // SetColor
    // ============================================================
    void Tetrahedron::SetColor(const Vector4& color)
    {
        assert(materialData_ && "Initialize() を先に呼んでください");
        materialData_->color = color;
    }

} // namespace EGGEngine