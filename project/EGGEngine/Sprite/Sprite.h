#pragma once
#include <string>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include<memory>

/// <summary>
/// 2Dスプライトの GPU リソース管理・描画クラス
///
/// 使い方:
///   uint32_t texHandle = TextureManager::GetInstance()->Load("resources/MHbrk.jpg");
///   Sprite* sprite = Sprite::Create(texHandle, { 100.0f, 50.0f });
///
///   // 毎フレーム
///   sprite->Draw();
///
///   // テクスチャ貼り替え
///   sprite->SetTextureHandle(otherTexHandle);
///
///   // 使い終わったら
///   delete sprite;
/// </summary>
namespace EGGEngine {

    class Sprite {
    public:

        /// <summary>
        /// スプライトを生成する。生成・GPUリソース初期化・テクスチャ設定を
        /// まとめて行う。テクスチャは事前に TextureManager::Load() で
        /// 読み込んでおいたハンドルを渡すこと。
        /// </summary>
        /// <param name="textureHandle">TextureManager::Load() で取得したハンドル</param>
        /// <param name="position">スクリーン座標 (アンカーポイントが置かれる位置、ピクセル)</param>
        /// <param name="color">乗算カラー (RGBA 0.0～1.0)</param>
        /// <param name="anchorPoint">アンカーポイント (0.0～1.0、{0.5,0.5}で中心)</param>
        /// <returns>生成されたスプライト（不要になったら呼び出し側で delete すること）</returns>
        static std::unique_ptr<Sprite> Create(
            uint32_t       textureHandle,
            const Vector2& position,
            const Vector4& color = { 1.0f, 1.0f, 1.0f, 1.0f },
            const Vector2& anchorPoint = { 0.0f, 0.0f });

        ~Sprite() = default;

        /// <summary>
        /// スプライトを描画する (引数で全パラメータを指定)。
        /// BeginFrame() ～ EndFrame() の間で呼ぶ。
        /// </summary>
        void Draw(
            const Vector2& position,
            float          rotation,
            const Vector2& scale,
            const Vector4& color);

        /// <summary>
        /// スプライトを描画する (セッターで設定した状態をそのまま使う)。
        /// </summary>
        void Draw();

        // -----------------------------------------------
        // セッター
        // -----------------------------------------------
        /// <summary>テクスチャを貼り替える (TextureManager のハンドルで指定)</summary>
        void SetTextureHandle(uint32_t textureHandle);

        /// <summary>ファイルパスから直接テクスチャを貼り替える (内部で TextureManager::Load を使用)</summary>
        void LoadTexture(const std::string& textureFilePath);

        /// <summary>スクリーン座標 (アンカーポイントが置かれる位置、ピクセル) を設定する</summary>
        void SetPosition(const Vector2& position) { position_ = position; isDirty_ = true; }

        /// <summary>サイズ (ピクセル) を直接指定する</summary>
        void SetSize(const Vector2& size) { size_ = size;         isDirty_ = true; }

        /// <summary>スケールを設定する (テクスチャサイズ基準)</summary>
        void SetScale(const Vector2& scale) { scale_ = scale;       isDirty_ = true; }

        /// <summary>回転角 (ラジアン) を設定する。アンカーポイントを軸に回転する</summary>
        void SetRotation(float rotation) { rotation_ = rotation; isDirty_ = true; }

        /// <summary>乗算カラー (RGBA 0.0～1.0) を設定する</summary>
        void SetColor(const Vector4& color);

        /// <summary>アンカーポイントを設定する (0.0～1.0、{0,0}=左上、{0.5,0.5}=中心、{1,1}=右下)</summary>
        void SetAnchorPoint(const Vector2& anchorPoint) { anchorPoint_ = anchorPoint; isDirty_ = true; }

        /// <summary>テクスチャ UV 左上を設定する (ピクセル単位)</summary>
        void SetTextureLeftTop(const Vector2& leftTop) { texLeftTop_ = leftTop; isDirty_ = true; }

        /// <summary>テクスチャ UV サイズを設定する (ピクセル単位、{0,0} でテクスチャ全体)</summary>
        void SetTextureSize(const Vector2& size) { texSize_ = size;       isDirty_ = true; }

        void SetUVScale(const Vector2& scale);
        void SetUVRotation(float rotation);
        void SetUVTranslate(const Vector2& translate);
        void SetUVTransform(
            const Vector2& scale,
            float rotation,
            const Vector2& translate);

        // -----------------------------------------------
        // ゲッター
        // -----------------------------------------------
        const Vector2& GetPosition()      const { return position_; }
        const Vector2& GetSize()          const { return size_; }
        const Vector2& GetScale()         const { return scale_; }
        float          GetRotation()      const { return rotation_; }
        const Vector4& GetColor()         const { return materialData_->color; }
        const Vector2& GetAnchorPoint()   const { return anchorPoint_; }
        uint32_t       GetTextureHandle() const { return textureHandle_; }

        const Vector2& GetUVScale() const { return uvScale_; }
        float GetUVRotation() const { return uvRotation_; }
        const Vector2& GetUVTranslate() const { return uvTranslate_; }

        //// Create() 以外からの生成を禁止する
        //Sprite() = default;

    private:

        /// <summary>GPU リソースを初期化する (Create() 内部から呼ばれる)</summary>
        void Initialize();

        void UpdateVertices();

        void UpdateUVTransform();
        
        // -----------------------------------------------
        // 頂点 / インデックスバッファ
        // -----------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
        D3D12_VERTEX_BUFFER_VIEW               vertexBufferView_ = {};
        VertexData* vertexData_ = nullptr;

        Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
        D3D12_INDEX_BUFFER_VIEW                indexBufferView_ = {};

        // -----------------------------------------------
        // 定数バッファ
        // -----------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
        Material* materialData_ = nullptr;

        Microsoft::WRL::ComPtr<ID3D12Resource> transformResource_;
        TransformationMatrix* transformData_ = nullptr;

        // Object3D用 RootSignature (Material, World, Texture, Light, ViewProjection の
        // 5パラメータ構成) を間借りして描画しているため、Spriteでは使わないが
        // param[3] (PS b1: Light) 用の CBV も用意しておく必要がある。
        // param[4] (VS b1: ViewProjection) は transformResource_ (単位行列) を使い回す。
        Microsoft::WRL::ComPtr<ID3D12Resource> lightResource_;
        DirectionalLight* lightData_ = nullptr;

        // -----------------------------------------------
        // テクスチャ (実体は TextureManager が保持。ここはハンドルと参照値のみ持つ)
        // -----------------------------------------------
        uint32_t                    textureHandle_ = 0;
        D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU_ = {};
        Vector2                     textureSizeActual_ = { 1.0f, 1.0f };

        // -----------------------------------------------
        // トランスフォームパラメータ
        // -----------------------------------------------
        Vector2 position_ = { 0.0f, 0.0f };
        Vector2 size_ = { 0.0f, 0.0f };
        Vector2 scale_ = { 1.0f, 1.0f };
        float   rotation_ = 0.0f;

        /// <summary>アンカーポイント (0.0～1.0、{0,0}=左上、{0.5,0.5}=中心)</summary>
        Vector2 anchorPoint_ = { 0.0f, 0.0f };

        // UV
        Vector2 texLeftTop_ = { 0.0f, 0.0f };
        Vector2 texSize_ = { 0.0f, 0.0f }; // {0,0} = テクスチャ全体

        bool isDirty_ = true;
        bool textureReady_ = false; // SetTextureHandle() 済みかどうか

        Vector2 uvScale_ = { 1.0f, 1.0f };
        float   uvRotation_ = 0.0f;
        Vector2 uvTranslate_ = { 0.0f, 0.0f };
    };

} // namespace EGGEngine