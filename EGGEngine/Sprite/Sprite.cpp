#include "Sprite.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include <cassert>
#include <cmath>

namespace EGGEngine {

    // ============================================================
    // Initialize  ― GPUリソースだけ確保、テクスチャはまだ読まない
    // ============================================================
    void Sprite::Initialize()
    {
        auto* dx = DirectXCommon::GetInstance();

        // --- 頂点バッファ (4頂点) ---
        vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * 4);
		vertexResource_->SetName(L"SpriteVertexBuffer");
        vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = sizeof(VertexData) * 4;
        vertexBufferView_.StrideInBytes = sizeof(VertexData);

        // --- インデックスバッファ (6インデックス: 三角形2枚) ---
        // 頂点配置:  0---1
        //            |   |
        //            2---3
        indexResource_ = dx->CreateBufferResource(sizeof(uint16_t) * 6);
		indexResource_->SetName(L"SpriteIndexBuffer");
        uint16_t* indexData = nullptr;
        indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData));
        indexData[0] = 0; indexData[1] = 1; indexData[2] = 2;
        indexData[3] = 1; indexData[4] = 3; indexData[5] = 2;
        indexResource_->Unmap(0, nullptr);

        indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
        indexBufferView_.SizeInBytes = sizeof(uint16_t) * 6;
        indexBufferView_.Format = DXGI_FORMAT_R16_UINT;

        // --- マテリアル定数バッファ ---
        materialResource_ = dx->CreateBufferResource(sizeof(Material));
		materialResource_->SetName(L"SpriteMaterialBuffer");
        materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
        materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
        materialData_->enableLighting = false;
        materialData_->uvTransform = Matrix4x4::MakeIdentity();

        // --- トランスフォーム定数バッファ ---
        transformResource_ = dx->CreateBufferResource(sizeof(TransformationMatrix));
        transformResource_->SetName(L"SpriteTransformBuffer");
        transformResource_->Map(0, nullptr, reinterpret_cast<void**>(&transformData_));
        transformData_->WVP = Matrix4x4::MakeIdentity();
        transformData_->World = Matrix4x4::MakeIdentity();
    }

    // ============================================================
    // LoadTexture  ― 複数回呼ぶと貼り替えられる
    // ============================================================
    void Sprite::LoadTexture(const std::string& textureFilePath)
    {
        assert(vertexData_ && "LoadTexture() の前に Initialize() を呼んでください");

        auto* dx = DirectXCommon::GetInstance();

        DirectX::ScratchImage mipImages = dx->LoadTexture(textureFilePath);
        const DirectX::TexMetadata& meta = mipImages.GetMetadata();

        // テクスチャリソースを新しく作り直す（貼り替え対応）
        textureResource_ = dx->CreateTextureResource(meta);
        auto intermediate = dx->UploadTextureData(textureResource_, mipImages);
        textureSrvHandleGPU_ = dx->CreateTextureSRV(textureResource_, meta);
        dx->ExecuteCommandsImmediately();

        textureSizeActual_ = {
            static_cast<float>(meta.width),
            static_cast<float>(meta.height)
        };

        // サイズをテクスチャに合わせてリセット
        size_ = textureSizeActual_;
        scale_ = { 1.0f, 1.0f };
        texLeftTop_ = { 0.0f, 0.0f };
        texSize_ = { 0.0f, 0.0f };

        textureReady_ = true;
        isDirty_ = true;
        UpdateVertices();
    }

    // ============================================================
    // Draw (引数でパラメータを毎回指定するオーバーロード)
    // ============================================================
    void Sprite::Draw(
        const Vector2& position,
        float          rotation,
        const Vector2& scale,
        const Vector4& color)
    {
        position_ = position;
        rotation_ = rotation;
        scale_ = scale;
        isDirty_ = true;
        SetColor(color);
        Draw();
    }

    // ============================================================
    // Draw (セッターで設定した状態をそのまま使う)
    // ============================================================
    void Sprite::Draw()
    {
        assert(vertexData_ && "Initialize() を先に呼んでください");
        assert(textureReady_ && "LoadTexture() を先に呼んでください");

        UpdateVertices();

        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(1, transformResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU_);
        cmd->IASetVertexBuffers(0, 1, &vertexBufferView_);
        cmd->IASetIndexBuffer(&indexBufferView_);
        cmd->DrawIndexedInstanced(6, 1, 0, 0, 0);
    }

    // ============================================================
    // UpdateVertices
    // ============================================================
    void Sprite::UpdateVertices()
    {
        if (!isDirty_) return;
        isDirty_ = false;

        auto* dx = DirectXCommon::GetInstance();
        const float screenW = static_cast<float>(dx->GetBackBufferWidth());
        const float screenH = static_cast<float>(dx->GetBackBufferHeight());

        // 実際の描画サイズ = テクスチャサイズ × スケール
        const float drawW = size_.x * scale_.x;
        const float drawH = size_.y * scale_.y;

        // UV 範囲
        Vector2 uvLT = {
            texLeftTop_.x / textureSizeActual_.x,
            texLeftTop_.y / textureSizeActual_.y
        };
        Vector2 uvSz = (texSize_.x == 0.0f && texSize_.y == 0.0f)
            ? Vector2{ 1.0f, 1.0f }
        : Vector2{ texSize_.x / textureSizeActual_.x, texSize_.y / textureSizeActual_.y };

        // ローカル空間 (中心原点)
        float left = -drawW * 0.5f;
        float right = drawW * 0.5f;
        float top = -drawH * 0.5f;
        float bottom = drawH * 0.5f;

        // 回転してスクリーン座標へ (ピボット = スプライト中心)
        float cosR = std::cos(rotation_);
        float sinR = std::sin(rotation_);
        float pivotX = position_.x + drawW * 0.5f;
        float pivotY = position_.y + drawH * 0.5f;

        auto Rotate = [&](float lx, float ly) -> Vector2 {
            return {
                pivotX + lx * cosR - ly * sinR,
                pivotY + lx * sinR + ly * cosR
            };
            };

        Vector2 p0 = Rotate(left, top);
        Vector2 p1 = Rotate(right, top);
        Vector2 p2 = Rotate(left, bottom);
        Vector2 p3 = Rotate(right, bottom);

        // スクリーン → NDC
        auto ToNDC = [&](const Vector2& p) -> Vector4 {
            return {
                (p.x / screenW) * 2.0f - 1.0f,
                1.0f - (p.y / screenH) * 2.0f,
                0.0f,
                1.0f
            };
            };

        vertexData_[0] = { ToNDC(p0), { uvLT.x,          uvLT.y          }, { 0,0,-1 } };
        vertexData_[1] = { ToNDC(p1), { uvLT.x + uvSz.x, uvLT.y          }, { 0,0,-1 } };
        vertexData_[2] = { ToNDC(p2), { uvLT.x,          uvLT.y + uvSz.y }, { 0,0,-1 } };
        vertexData_[3] = { ToNDC(p3), { uvLT.x + uvSz.x, uvLT.y + uvSz.y }, { 0,0,-1 } };

        transformData_->World = Matrix4x4::MakeIdentity();
        transformData_->WVP = Matrix4x4::MakeIdentity();
    }

    // ============================================================
    // SetColor
    // ============================================================
    void Sprite::SetColor(const Vector4& color)
    {
        assert(materialData_ && "Initialize() を先に呼んでください");
        materialData_->color = color;
    }

} // namespace EGGEngine