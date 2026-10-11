#include "Sprite.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"
#include <cassert>
#include <cmath>

namespace EGGEngine {

    // ============================================================
    // Create ― new + Initialize + テクスチャ設定をまとめて行う
    // ============================================================
    std::unique_ptr<Sprite> Sprite::Create(
        uint32_t       textureHandle,
        const Vector2& position,
        const Vector4& color,
        const Vector2& anchorPoint)
    {
        std::unique_ptr<Sprite> sprite = std::unique_ptr<Sprite>(new Sprite());
        sprite->Initialize();
        sprite->SetTextureHandle(textureHandle);

        sprite->position_ = position;
        sprite->anchorPoint_ = anchorPoint;
        sprite->SetColor(color);
        sprite->isDirty_ = true;

        return sprite;
    }

    // ============================================================
    // Initialize  ― GPUリソースだけ確保、テクスチャはまだ設定しない
    // ============================================================
    void Sprite::Initialize()
    {
        auto* dx = DirectXCommon::GetInstance();

        // --- 頂点バッファ (4頂点) ---
        vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * 4);
        vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = sizeof(VertexData) * 4;
        vertexBufferView_.StrideInBytes = sizeof(VertexData);

        // --- インデックスバッファ (6インデックス: 三角形2枚) ---
        // 頂点配置:  0---1
        //            |   |
        //            2---3
        indexResource_ = dx->CreateBufferResource(sizeof(uint16_t) * 6);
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
        materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
        materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
        materialData_->enableLighting = false;
        materialData_->uvTransform = Matrix4x4::MakeIdentity();

        // --- トランスフォーム定数バッファ ---
        transformResource_ = dx->CreateBufferResource(sizeof(TransformationMatrix));
        transformResource_->Map(0, nullptr, reinterpret_cast<void**>(&transformData_));
        transformData_->WVP = Matrix4x4::MakeIdentity();
        transformData_->World = Matrix4x4::MakeIdentity();

        // --- ライト定数バッファ ---
        // Object3D用 RootSignature の param[3] (PS b1: Light) がバインド必須のため用意する。
        // Sprite自体はライティングを使わない (materialData_->enableLighting = false) が、
        // シェーダのcbuffer宣言自体は常に読まれるため、有効なCBVが無いと
        // GPUベース検証で ROOT_ARGUMENT_UNINITIALIZED になる。
        lightResource_ = dx->CreateBufferResource(sizeof(DirectionalLight));
        lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
        *lightData_ = DirectionalLight{};
    }

    // ============================================================
    // SetTextureHandle  ― TextureManager からハンドルでテクスチャを貼り替える
    // ============================================================
    void Sprite::SetTextureHandle(uint32_t textureHandle)
    {
        assert(vertexData_ && "SetTextureHandle() は Sprite::Create() で生成した後に呼んでください");

        auto* tm = TextureManager::GetInstance();

        textureHandle_ = textureHandle;
        textureSrvHandleGPU_ = tm->GetGPUSRVHandle(textureHandle);

        // TextureManager にサイズ専用ゲッターが無いため、
        // リソースデスクリプタの Width / Height から実サイズを求める
        D3D12_RESOURCE_DESC desc = tm->GetResourceDesc(textureHandle);
        textureSizeActual_ = {
            static_cast<float>(desc.Width),
            static_cast<float>(desc.Height)
        };

        // サイズをテクスチャに合わせてリセット
        size_ = textureSizeActual_;
        scale_ = { 1.0f, 1.0f };
        texLeftTop_ = { 0.0f, 0.0f };
        texSize_ = { 0.0f, 0.0f };

        textureReady_ = true;
        isDirty_ = true;
    }

    // ============================================================
    // LoadTexture  ― ファイルパスから直接貼り替える（内部で TextureManager を使用）
    // ============================================================
    void Sprite::LoadTexture(const std::string& textureFilePath)
    {
        // TextureManager::Load は静的関数 (内部で GetInstance() を使う)
        uint32_t handle = TextureManager::Load(textureFilePath);
        SetTextureHandle(handle);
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
        assert(vertexData_ && "Sprite::Create() で生成してください");
        assert(textureReady_ && "SetTextureHandle() を先に呼んでください");

        UpdateVertices();

        auto cmd = DirectXCommon::GetInstance()->GetCommandList();
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootConstantBufferView(1, transformResource_->GetGPUVirtualAddress());
        cmd->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU_);
        cmd->SetGraphicsRootConstantBufferView(3, lightResource_->GetGPUVirtualAddress());
        // param[4] (ViewProjection) は 2D描画では単位行列でよいので transformResource_ を使い回す
        cmd->SetGraphicsRootConstantBufferView(4, transformResource_->GetGPUVirtualAddress());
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

        // ローカル空間 (アンカーポイントを原点とする)
        // anchorPoint_ = {0,0} なら左上原点、{0.5,0.5} なら中心、{1,1} なら右下が原点になる
        float left = -drawW * anchorPoint_.x;
        float right = drawW * (1.0f - anchorPoint_.x);
        float top = -drawH * anchorPoint_.y;
        float bottom = drawH * (1.0f - anchorPoint_.y);

        // 回転してスクリーン座標へ (ピボット = アンカーポイント = position_ そのもの)
        float cosR = std::cos(rotation_);
        float sinR = std::sin(rotation_);
        float pivotX = position_.x;
        float pivotY = position_.y;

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
        assert(materialData_ && "Sprite::Create() で生成してください");
        materialData_->color = color;
    }

    void Sprite::SetUVScale(const Vector2& scale)
    {
        uvScale_ = scale;
        UpdateUVTransform();
    }

    void Sprite::SetUVRotation(float rotation)
    {
        uvRotation_ = rotation;
        UpdateUVTransform();
    }

    void Sprite::SetUVTranslate(const Vector2& translate)
    {
        uvTranslate_ = translate;
        UpdateUVTransform();
    }

    void Sprite::SetUVTransform(
        const Vector2& scale,
        float rotation,
        const Vector2& translate)
    {
        uvScale_ = scale;
        uvRotation_ = rotation;
        uvTranslate_ = translate;

        UpdateUVTransform();
    }

    void Sprite::UpdateUVTransform()
    {
        materialData_->uvTransform = Matrix4x4::MakeAffinMatrix(
            { uvScale_.x, uvScale_.y, 1.0f },
            { 0.0f, 0.0f, uvRotation_ },
            { uvTranslate_.x, uvTranslate_.y, 0.0f }
        );
    }

} // namespace EGGEngine