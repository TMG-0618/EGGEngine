#pragma once
#include <cstdint>
#include <wrl.h>
#include <d3d12.h>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    /// <summary>
    /// 平行光源の反射モデル。
    /// シェーダ側 (Object3D.PS.hlsl) の gDirectionalLight.lightingMode と対応させる。
    /// </summary>
    enum class LightingMode : int32_t {
        kLambert = 0,     // ランバート反射 (NdotLをそのまま使う)
        kHalfLambert = 1, // ハーフランバート反射 ((NdotL*0.5+0.5)^2 を使う。裏面が真っ黒にならず柔らかい陰影になる)
        None = 2,         // lightingを施さない
    };

    /// <summary>
    /// 鏡面反射 (ハイライト) の種類。シェーダ側の gDirectionalLight.specularMode と対応させる。
    /// </summary>
    enum class SpecularMode : int32_t {
        kNone = 0,   // 鏡面反射なし (拡散反射だけ)
        kPhong = 1,  // フォンの反射モデル (光の反射ベクトルと視線の向きでハイライトを出す)
        kBlinnPhong = 2, // ブリン・フォンの反射モデル (ライトとカメラの中間の向き = ハーフベクトルと法線でハイライトを出す)
    };

    /// <summary>
    /// 平行光源クラス。
    /// Camera / WorldTransform と同様に自前でGPU定数バッファを持ち、
    /// Draw() 側は GetConstBuffer() をそのまま RootCBV にバインドするだけで良い。
    ///
    /// 使い方:
    ///   Light light;
    ///   light.Initialize();
    ///   light.SetDirection({ 0.0f, -1.0f, 0.0f });
    ///   light.SetLightingMode(LightingMode::kHalfLambert); // 動的に切り替え可能
    ///
    ///   // 毎フレーム (Model/Sphere/Triangle 等の Draw() に渡す)
    ///   model->Draw(worldTransform, camera, light);
    /// </summary>
    class Light {
    public:
        /// <summary>GPU定数バッファを確保する</summary>
        void Initialize();

        // -----------------------------------------------
        // セッター
        // -----------------------------------------------
        void SetColor(const Vector4& color) { data_->color = color; }
        void SetDirection(const Vector3& direction) { data_->direction = direction; }
        void SetIntensity(float intensity) { data_->intensity = intensity; }

        /// <summary>ランバート反射／ハーフランバート反射を動的に切り替える</summary>
        void SetLightingMode(LightingMode mode) { data_->lightingMode = static_cast<int32_t>(mode); }

        /// <summary>
        /// 世界の最低輝度 (0 〜 1)。光が届かない面 (裏側・真下など) でも、元の色のこの割合までは明るさを残す。
        /// 0 = 今まで通り (真っ黒になりうる)。0.3 くらいで「暗いけど色は分かる」程度
        /// </summary>
        void SetMinBrightness(float brightness) { data_->minBrightness = brightness < 0.0f ? 0.0f : (brightness > 1.0f ? 1.0f : brightness); }

        /// <summary>鏡面反射 (ハイライト) の種類</summary>
        void SetSpecularMode(SpecularMode mode) { data_->specularMode = static_cast<int32_t>(mode); }
        /// <summary>標準の光沢度。マテリアルの shininess が 0 以下のモデルはこれを使う (大きいほど鋭いハイライト)</summary>
        void SetShininess(float shininess) { data_->shininess = shininess < 1.0f ? 1.0f : shininess; }
        // -----------------------------------------------
        // ゲッター
        // -----------------------------------------------
        const Vector4& GetColor()         const { return data_->color; }
        const Vector3& GetDirection()     const { return data_->direction; }
        float          GetIntensity()     const { return data_->intensity; }
        LightingMode   GetLightingMode()  const { return static_cast<LightingMode>(data_->lightingMode); }
        float          GetMinBrightness() const { return data_->minBrightness; }
        SpecularMode   GetSpecularMode()  const { return static_cast<SpecularMode>(data_->specularMode); }
        float          GetShininess()     const { return data_->shininess; }

        /// <summary>Draw() で SetGraphicsRootConstantBufferView にそのまま渡すための定数バッファ</summary>
        ID3D12Resource* GetConstBuffer() const { return resource_.Get(); }

    private:
        // シェーダ側 cbuffer と1:1で対応するレイアウト。
        // Vector4(16) + Vector3(12)+float(4)=16 + int32(4)+float(4)+int32(4)+float(4)=16 で計48byte、
        // HLSLの16byteパッキング境界にちょうど揃う。
        struct ConstBufferData {
            Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
            Vector3 direction = { 0.0f, -1.0f, 0.0f };
            float   intensity = 1.0f;
            int32_t lightingMode = 0; // 0:Lambert, 1:HalfLambert (LightingMode と対応)
            float   minBrightness = 0.0f; // 世界の最低輝度 (SetMinBrightness)
            int32_t specularMode = 0;     // 鏡面反射 (SpecularMode と対応)
            float   shininess = 32.0f;    // 標準の光沢度 (SetShininess)
        };

        Microsoft::WRL::ComPtr<ID3D12Resource> resource_;
        ConstBufferData* data_ = nullptr;
    };

} // namespace EGGEngine