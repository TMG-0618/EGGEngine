#include "Light.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <cmath>

namespace EGGEngine {

    void Light::Initialize()
    {
        auto* dx = DirectXCommon::GetInstance();

        resource_ = dx->CreateBufferResource(sizeof(ConstBufferData));
        resource_->SetName(L"LightConstBuffer");
        resource_->Map(0, nullptr, reinterpret_cast<void**>(&data_));
        *data_ = ConstBufferData{};
    }

    void Light::SetPointLight(int index, const PointLight& pointLight)
    {
        if (index < 0 || index >= kMaxPointLights || !data_) return;
        auto& d = data_->pointLights[index];
        d.color = pointLight.color;
        d.position = pointLight.position;
        d.intensity = pointLight.intensity < 0.0f ? 0.0f : pointLight.intensity;
        d.radius = pointLight.radius < 0.001f ? 0.001f : pointLight.radius;
        d.decay = pointLight.decay < 0.0f ? 0.0f : pointLight.decay;
        d.attenuation = static_cast<int32_t>(pointLight.attenuation);
    }

    void Light::SetSpotLight(int index, const SpotLight& spotLight)
    {
        if (index < 0 || index >= kMaxSpotLights || !data_) return;
        auto& d = data_->spotLights[index];
        d.color = spotLight.color;
        d.position = spotLight.position;
        d.intensity = spotLight.intensity < 0.0f ? 0.0f : spotLight.intensity;
        const float length = std::sqrt(spotLight.direction.x * spotLight.direction.x +
            spotLight.direction.y * spotLight.direction.y + spotLight.direction.z * spotLight.direction.z);
        d.direction = length > 1e-5f ? Vector3{ spotLight.direction.x / length, spotLight.direction.y / length, spotLight.direction.z / length }
                                     : Vector3{ 0.0f, -1.0f, 0.0f };
        d.distance = spotLight.distance < 0.001f ? 0.001f : spotLight.distance;
        d.decay = spotLight.decay < 0.0f ? 0.0f : spotLight.decay;

        // 角度の検証はここ (設定側) で行い、シェーダでは例外的な処理をしない。
        //   angle : 0.1 〜 89.9 度、falloffStart : 0 〜 angle より少し小さい角度 (同じだと 0 除算になる)
        constexpr float kDegToRad = 3.14159265358979f / 180.0f;
        const float angle = spotLight.angle < 0.1f ? 0.1f : (spotLight.angle > 89.9f ? 89.9f : spotLight.angle);
        float falloffStart = spotLight.falloffStart < 0.0f ? 0.0f : spotLight.falloffStart;
        if (falloffStart > angle - 0.05f) falloffStart = angle - 0.05f;
        if (falloffStart < 0.0f) falloffStart = 0.0f;
        d.cosAngle = std::cos(angle * kDegToRad);
        d.cosFalloffStart = std::cos(falloffStart * kDegToRad);
        if (d.cosFalloffStart - d.cosAngle < 1e-5f) d.cosFalloffStart = d.cosAngle + 1e-5f;
    }

    void Light::SetSpotLightCount(int count)
    {
        if (!data_) return;
        data_->spotLightCount = count < 0 ? 0 : (count > kMaxSpotLights ? kMaxSpotLights : count);
    }

    void Light::SetPointLightCount(int count)
    {
        if (!data_) return;
        data_->pointLightCount = count < 0 ? 0 : (count > kMaxPointLights ? kMaxPointLights : count);
    }

} // namespace EGGEngine