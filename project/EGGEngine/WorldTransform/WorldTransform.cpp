#include "WorldTransform.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include <cassert>
#include <cmath>

namespace EGGEngine {

    WorldTransform::~WorldTransform() {
        if (!constBuffer_) return;
        constBuffer_->Unmap(0, nullptr);
        DirectXCommon::RecycleBuffer(constBuffer_);    // 弾などで作っては消すので、次のオブジェクトで使い直す
    }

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
        constMap->matWorldInverseTranspose = ComputeInverseTranspose(matWorld_);
    }

    void WorldTransform::SetWorldMatrix(const Matrix4x4& world)
    {
        matWorld_ = world;
        if (constMap) {
            constMap->matWorld = matWorld_;
            constMap->matWorldInverseTranspose = ComputeInverseTranspose(matWorld_);
        }
    }

    Matrix4x4 WorldTransform::ComputeInverseTranspose(const Matrix4x4& world)
    {
        // 法線の変換に使うのは左上の 3x3 だけ。その行列式が 0 (どれかの軸の大きさが 0) なら逆行列は作れない
        const float (&m)[4][4] = world.m;
        const float det =
            m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
            m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
            m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        if (std::fabs(det) < 1e-12f) return world;
        return Matrix4x4::Transpose(Matrix4x4::Inverse(world));
    }

    void WorldTransform::ComputeLocalToWorld()
    {
        matWorld_ = Quaternion::MakeAffineMatrix(scale_, rotation_, translate_);

        if (parent_) {
            matWorld_ = Matrix4x4::Multiply(matWorld_, parent_->matWorld_);
        }
    }
}