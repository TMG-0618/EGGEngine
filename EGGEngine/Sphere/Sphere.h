#pragma once
#include <array>
#include <cstdint>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Math/Vector/Vector2/Vector2.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    class Camera;
    class WorldTransform;

    /// <summary>
    /// 球体の描画管理クラス。
    /// 緯度・経度分割 (kSubdivision) で球面上の頂点位置を計算し、
    /// テクスチャを球全体にラップして貼り付ける。
    /// インデックスバッファは使わず、1マスあたり6頂点(三角形2枚)で描画する。
    ///
    /// 使い方:
    ///   Sphere sphere;
    ///   sphere.Initialize();
    ///
    ///   // 毎フレーム
    ///   sphere.Draw(textureHandle, worldTransform, 1.0f, { 1,1,1,1 }, camera, light);
    /// </summary>
    class Sphere {
    public:
        /// <summary>GPUリソースを初期化し、単位球(半径1)の頂点データを計算しておく</summary>
        void Initialize();

        /// <summary>
        /// 球体を描画する。
        /// </summary>
        /// <param name="textureHandle">TextureManager::Load() で取得したハンドル。省略時は白1x1のダミーテクスチャで描画する</param>
        /// <param name="worldTransform">ワールド変換 (位置・回転・スケール)</param>
        /// <param name="radius">球の半径</param>
        /// <param name="color">乗算カラー (RGBA 0.0～1.0)</param>
        /// <param name="camera">カメラ (ViewProjection用)</param>
        /// <param name="light">平行光源 (Lightクラス。ランバート/ハーフランバートは light.SetLightingMode() で切り替える)</param>
        void Draw(
            const WorldTransform& worldTransform,
            float                   radius,
            const Vector4& color,
            const Camera& camera,
            const Light& light,
            uint32_t                textureHandle = kInvalidTextureHandle);

        /// <summary>乗算カラーを設定する</summary>
        void SetColor(const Vector4& color);

    private:
        // textureHandle を省略した時に使うダミーテクスチャ用の無効値
        static constexpr uint32_t kInvalidTextureHandle = 0xFFFFFFFFu;

        // 分割数 (縦横同じ)。多いほど滑らかになる。16分割でほぼ球に見える
        static constexpr uint32_t kSubdivision = 16;
        // 1マスにつき三角形2枚=6頂点 (インデックスバッファは使わない)
        static constexpr uint32_t kVertexCount = kSubdivision * kSubdivision * 6;

        /// <summary>半径を反映して vertexData_ を再計算する (radius が変化した時だけ呼ぶ)</summary>
        void UpdateVertexPositions(float radius);

        /// <summary>textureHandle省略時用の白1x1ダミーテクスチャを生成する</summary>
        void InitializeDummyTexture();

        // -----------------------------------------------
        // 頂点バッファ
        // -----------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
        D3D12_VERTEX_BUFFER_VIEW               vertexBufferView_ = {};
        VertexData* vertexData_ = nullptr;

        // 単位球 (半径1) の各頂点の方向ベクトル。法線としてもそのまま使い回せる。
        // Draw() で radius を掛けた値を position に書き込む。
        std::array<Vector3, kVertexCount> unitDirections_{};
        std::array<Vector2, kVertexCount> texcoords_{};

        // -----------------------------------------------
        // 定数バッファ
        // -----------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
        Material* materialData_ = nullptr;

        // -----------------------------------------------
        // textureHandle 省略時用の白1x1ダミーテクスチャ
        // -----------------------------------------------
        Microsoft::WRL::ComPtr<ID3D12Resource> dummyTextureResource_;
        D3D12_GPU_DESCRIPTOR_HANDLE             dummyTextureSrvHandleGPU_ = {};

        // 直前に描画した半径。変化した時だけ頂点バッファを再計算する
        float lastRadius_ = -1.0f;
    };

} // namespace EGGEngine