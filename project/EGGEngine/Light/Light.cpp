#include "Light.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"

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

    void Light::SetPointLightCount(int count)
    {
        if (!data_) return;
        data_->pointLightCount = count < 0 ? 0 : (count > kMaxPointLights ? kMaxPointLights : count);
    }

} // namespace EGGEngine