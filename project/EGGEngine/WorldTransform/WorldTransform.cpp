#include "WorldTransform.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <cassert>

namespace EGGEngine {

    void WorldTransform::Initialize() {
        CreateConstBuffer();
        Map();
        TransferMatrix();
    }

    void WorldTransform::CreateConstBuffer() {
        constBuffer_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(ConstBufferDataWorldTransform));
        constBuffer_->SetName(L"WorldTransformConstBuffer");
    }

    void WorldTransform::Map() {
        constBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&constMap));
    }

    void WorldTransform::TransferMatrix() {
        ComputeLocalToWorld();

        assert(constMap);
        constMap->matWorld = matWorld_;
    }

    void WorldTransform::SetWorldMatrix(const Matrix4x4& world)
    {
        matWorld_ = world;
        if (constMap) constMap->matWorld = matWorld_;
    }

    void WorldTransform::ComputeLocalToWorld()
    {
        matWorld_ = Matrix4x4::MakeAffinMatrix(scale_, rotate_, translate_);

        if (parent_) {
            matWorld_ = Matrix4x4::Multiply(matWorld_, parent_->matWorld_);
        }
    }
}