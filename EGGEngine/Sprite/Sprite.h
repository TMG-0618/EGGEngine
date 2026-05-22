#pragma once
#include <string>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

/// <summary>
/// 2Dスプライトの GPU リソース管理・描画クラス
///
/// 使い方:
///   Sprite sprite;
///   sprite.Initialize();
///   sprite.LoadTexture("resources/texture.png");
///
///   // 毎フレーム
///   sprite.Draw({ 100.0f, 200.0f }, 0.0f, { 1.0f, 1.0f }, { 1,1,1,1 });
///
///   // テクスチャ貼り替え
///   sprite.LoadTexture("resources/other.png");
/// </summary>
namespace EGGEngine {

    class Sprite {
    public:
        Sprite() = default;
        ~Sprite() = default;

        /// <summary>GPU リソースを初期化する。使用前に必ず呼ぶこと。</summary>
        void Initialize();

        /// <summary>
        /// テクスチャを読み込む。複数回呼ぶと貼り替えられる。
        /// Initialize() の後ならいつでも呼べる。
        /// </summary>
        /// <param name="textureFilePath">テクスチャのファイルパス ("resources/..." など)</param>
        void LoadTexture(const std::string& textureFilePath);

        /// <summary>
        /// スプライトを描画する (引数で全パラメータを指定)。
        /// BeginFrame() ～ EndFrame() の間で呼ぶ。
        /// </summary>
        /// <param name="position">スクリーン座標 (左上原点・ピクセル)</param>
        /// <param name="rotation">回転角 (ラジアン)</param>
        /// <param name="scale">スケール (1.0f で等倍)</param>
        /// <param name="color">乗算カラー (RGBA 0.0～1.0)</param>
        void Draw(
            const Vector2& position,
            float          rotation = 0.0f,
            const Vector2& scale = { 1.0f, 1.0f },
            const Vector4& color = { 1.0f, 1.0f, 1.0f, 1.0f });

        /// <summary>
        /// スプライトを描画する (セッターで設定した状態をそのまま使う)。
        /// </summary>
        void Draw();

        // -----------------------------------------------
        // セッター
        // -----------------------------------------------
        /// <summary>スクリーン座標 (左上原点・ピクセル) を設定する</summary>
        void SetPosition(const Vector2& position) { position_ = position; isDirty_ = true; }

        /// <summary>サイズ (ピクセル) を直接指定する</summary>
        void SetSize(const Vector2& size) { size_ = size;         isDirty_ = true; }

        /// <summary>スケールを設定する (LoadTexture後のテクスチャサイズ基準)</summary>
        void SetScale(const Vector2& scale) { scale_ = scale;       isDirty_ = true; }

        /// <summary>回転角 (ラジアン) を設定する</summary>
        void SetRotation(float rotation) { rotation_ = rotation; isDirty_ = true; }

        /// <summary>乗算カラー (RGBA 0.0～1.0) を設定する</summary>
        void SetColor(const Vector4& color);

        /// <summary>テクスチャ UV 左上を設定する (ピクセル単位)</summary>
        void SetTextureLeftTop(const Vector2& leftTop) { texLeftTop_ = leftTop; isDirty_ = true; }

        /// <summary>テクスチャ UV サイズを設定する (ピクセル単位、{0,0} でテクスチャ全体)</summary>
        void SetTextureSize(const Vector2& size) { texSize_ = size;       isDirty_ = true; }

        // -----------------------------------------------
        // ゲッター
        // -----------------------------------------------
        const Vector2& GetPosition() const { return position_; }
        const Vector2& GetSize()     const { return size_; }
        const Vector2& GetScale()    const { return scale_; }
        float          GetRotation() const { return rotation_; }

    private:
        void UpdateVertices();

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

        // -----------------------------------------------
        // テクスチャ
        // -----------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> textureResource_;
        D3D12_GPU_DESCRIPTOR_HANDLE            textureSrvHandleGPU_ = {};
        Vector2                                textureSizeActual_ = { 1.0f, 1.0f };

        // -----------------------------------------------
        // トランスフォームパラメータ
        // -----------------------------------------------
        Vector2 position_ = { 0.0f, 0.0f };
        Vector2 size_ = { 0.0f, 0.0f };
        Vector2 scale_ = { 1.0f, 1.0f };
        float   rotation_ = 0.0f;

        // UV
        Vector2 texLeftTop_ = { 0.0f, 0.0f };
        Vector2 texSize_ = { 0.0f, 0.0f }; // {0,0} = テクスチャ全体

        bool isDirty_ = true;
        bool textureReady_ = false; // LoadTexture() 済みかどうか
    };

} // namespace EGGEngine