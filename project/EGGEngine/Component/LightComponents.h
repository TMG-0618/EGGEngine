#pragma once
// ============================================================
// ライトのコンポーネント
//
//   PointLight : ポイントライト (点光源)。オブジェクトの位置から全方向に光が出て、離れるほど暗くなる
//     ・シーンに置ける数は Light::kMaxPointLights (4) 個まで (ヒエラルキーの上から順に使う)
//     ・減衰 (attenuation)
//         Radius        : radius で光が 0 になる。decay が大きいほど急に暗くなる (調整しやすい)
//         InverseSquare : 逆二乗の法則 (1 / 距離^2)。物理的だが範囲の制限はない
//     ・エディタでは、ライトの位置に印、届く範囲 (radius) に球が表示される
//     ・コードから : light->SetIntensity(2.0f); light->SetEnabled(false); など
//
//   SpotLight : スポットライト。オブジェクトの位置から、オブジェクトの向き (direction をオブジェクトの回転で回した向き) へ円錐状に光が出る
//     ・シーンに置ける数は Light::kMaxSpotLights (4) 個まで
//     ・distance / decay : 距離による減衰 (ポイントライトの Radius と同じ)
//     ・angle : 光が当たる角度 (中心からの半角、度)。falloffStart : ここまでは減衰せず、angle に向けて暗くなる
//     ・エディタでは、光の円錐 (外側 = angle、内側 = falloffStart) が表示される
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    struct PointLightSettings {
        Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };   // ライトの色
        float intensity = 1.0f;                     // 輝度
        float radius = 5.0f;                        // ライトの届く最大距離 (Radius のとき)
        float decay = 2.0f;                         // 減衰率 (Radius のとき)
        std::string attenuation = "Radius";         // Radius / InverseSquare
        bool enabled = true;
        bool shadows = false;                       // 影を落とす (シーンの Shadows が有効なとき。radius までの範囲。重いので必要なライトだけ)
    };

    const std::vector<std::string>& PointLightAttenuations();
    void ReflectPointLightSettings(PropertyVisitor& v, PointLightSettings& s);
    PointLightSettings ReadPointLightSettings(const nlohmann::json& params);

    class PointLightComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectPointLightSettings(v, settings_); }

        PointLightSettings& Settings() { return settings_; }
        const PointLightSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void SetColor(const Vector4& color) { settings_.color = color; }
        void SetIntensity(float intensity) { settings_.intensity = intensity; }
        void SetRadius(float radius) { settings_.radius = radius; }
        void SetDecay(float decay) { settings_.decay = decay; }
        void SetEnabled(bool enabled) { settings_.enabled = enabled; }
        bool IsEnabled() const { return settings_.enabled; }

    private:
        PointLightSettings settings_;
    };

    struct SpotLightSettings {
        Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };   // ライトの色
        float intensity = 4.0f;                     // 輝度
        Vector3 direction{ 0.0f, -1.0f, 0.0f };    // 向き (オブジェクトのローカル。オブジェクトの回転で回る)
        float distance = 10.0f;                     // ライトの届く最大距離
        float decay = 2.0f;                         // 減衰率
        float angle = 30.0f;                        // 光が当たる角度 (度)
        float falloffStart = 20.0f;                 // Falloff の始まる角度 (度。angle より小さく)
        bool enabled = true;
        bool shadows = false;                       // 影を落とす (シーンの Shadows が有効なとき。distance までの範囲)
    };

    void ReflectSpotLightSettings(PropertyVisitor& v, SpotLightSettings& s);
    SpotLightSettings ReadSpotLightSettings(const nlohmann::json& params);

    class SpotLightComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectSpotLightSettings(v, settings_); }

        SpotLightSettings& Settings() { return settings_; }
        const SpotLightSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void SetColor(const Vector4& color) { settings_.color = color; }
        void SetIntensity(float intensity) { settings_.intensity = intensity; }
        void SetAngle(float angleDegrees) { settings_.angle = angleDegrees; }
        void SetFalloffStart(float angleDegrees) { settings_.falloffStart = angleDegrees; }
        void SetEnabled(bool enabled) { settings_.enabled = enabled; }
        bool IsEnabled() const { return settings_.enabled; }

    private:
        SpotLightSettings settings_;
    };

} // namespace EGGEngine
