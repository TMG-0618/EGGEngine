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

} // namespace EGGEngine