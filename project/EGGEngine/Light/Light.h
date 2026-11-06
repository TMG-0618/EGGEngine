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
    /// ポイントライトの減衰の仕方。シェーダ側の PointLight.attenuation と対応させる。
    /// </summary>
    enum class PointLightAttenuation : int32_t {
        kRadius = 0,        // 範囲 (radius) と減衰率 (decay) : pow(saturate(1 - 距離 / radius), decay)。radius より遠くは 0
        kInverseSquare = 1, // 逆二乗の法則 : 1 / 距離^2 (物理的。範囲の制限はない)
    };

    /// <summary>
    /// ポイントライト (点光源) 1 つ分の設定。位置から全方向に光が出て、離れるほど暗くなる。
    /// </summary>
    struct PointLight {
        Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };  // ライトの色
        Vector3 position = { 0.0f, 0.0f, 0.0f };     // ライトの位置 (ワールド座標)
        float intensity = 1.0f;                      // 輝度
        float radius = 5.0f;                         // ライトの届く最大距離 (kRadius のとき)
        float decay = 2.0f;                          // 減衰率。大きいほど急に暗くなる (kRadius のとき)
        PointLightAttenuation attenuation = PointLightAttenuation::kRadius;
    };

    /// <summary>
    /// スポットライト 1 つ分の設定。位置から direction の向きに円錐状に光が出る。
    ///   ・距離による減衰 : pow(saturate(1 - 距離 / distance), decay) (ポイントライトの Radius と同じ)
    ///   ・角度による減衰 (Falloff) : 中心から falloffStart までは 1、angle で 0 になる
    /// </summary>
    struct SpotLight {
        Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };  // ライトの色
        Vector3 position = { 0.0f, 3.0f, 0.0f };     // ライトの位置 (ワールド座標)
        float intensity = 4.0f;                      // 輝度
        Vector3 direction = { 0.0f, -1.0f, 0.0f };   // スポットライトの向き (ワールド)
        float distance = 10.0f;                      // ライトの届く最大距離
        float decay = 2.0f;                          // 減衰率
        float angle = 30.0f;                         // 光が当たる角度 (中心からの半角、度)。ここで 0 になる
        float falloffStart = 20.0f;                  // Falloff の始まる角度 (度)。ここまでは減衰しない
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
        // ライト・影を、この大きさ (ワールドの長さ) のドットのマスごとに当てる (シーンのボクセルの設定)。0 で普通
        void SetVoxelLightSize(float size) { data_->voxelLightSize = size < 0.0f ? 0.0f : size; }
        // -----------------------------------------------
        // ポイントライト (最大 kMaxPointLights 個。平行光源と同じ定数バッファに入れて送る)
        // -----------------------------------------------
        static constexpr int kMaxPointLights = 4;
        /// <summary>index 番目のポイントライトを設定する (index は 0 〜 kMaxPointLights-1)</summary>
        void SetPointLight(int index, const PointLight& pointLight);
        /// <summary>使うポイントライトの数 (0 〜 kMaxPointLights)。0 ならポイントライトなし</summary>
        void SetPointLightCount(int count);
        void ClearPointLights() { SetPointLightCount(0); }
        int GetPointLightCount() const { return data_->pointLightCount; }
        // -----------------------------------------------
        // スポットライト (最大 kMaxSpotLights 個)
        // -----------------------------------------------
        static constexpr int kMaxSpotLights = 4;
        /// <summary>index 番目のスポットライトを設定する。角度は度で渡す (cos はここで計算する)</summary>
        void SetSpotLight(int index, const SpotLight& spotLight);
        void SetSpotLightCount(int count);
        void ClearSpotLights() { SetSpotLightCount(0); }
        int GetSpotLightCount() const { return data_->spotLightCount; }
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
            // ---- ポイントライト (シェーダ側の PointLight と 1:1。1 個 48byte) ----
            int32_t pointLightCount = 0;
            float   voxelLightSize = 0.0f;    // シーン全体のドットのライト (SetVoxelLightSize)。0 = 普通
            float   padding[2] = {};
            struct PointLightData {
                Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
                Vector3 position = { 0.0f, 0.0f, 0.0f };
                float   intensity = 1.0f;
                float   radius = 5.0f;
                float   decay = 2.0f;
                int32_t attenuation = 0;
                float   padding = 0.0f;
            } pointLights[kMaxPointLights];
            // ---- スポットライト (シェーダ側の SpotLight と 1:1。1 個 64byte) ----
            int32_t spotLightCount = 0;
            float   padding2[3] = {};
            struct SpotLightData {
                Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
                Vector3 position = { 0.0f, 0.0f, 0.0f };
                float   intensity = 1.0f;
                Vector3 direction = { 0.0f, -1.0f, 0.0f };
                float   distance = 10.0f;
                float   decay = 2.0f;
                float   cosAngle = 0.866f;        // 光が当たる角度の cos
                float   cosFalloffStart = 0.94f;  // Falloff の始まる角度の cos (cosAngle より大きい)
                float   padding = 0.0f;
            } spotLights[kMaxSpotLights];
        };

        Microsoft::WRL::ComPtr<ID3D12Resource> resource_;
        ConstBufferData* data_ = nullptr;
    };

} // namespace EGGEngine