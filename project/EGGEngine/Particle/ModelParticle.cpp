#include "ModelParticle.h"

#include <algorithm>
#include <cmath>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

    ModelParticle::~ModelParticle() {
        for (auto& f : fragments_) {
            if (f.materialResource && f.material) f.materialResource->Unmap(0, nullptr);
        }
    }

    void ModelParticle::Initialize(std::unique_ptr<Model> model, uint32_t maxParticles) {
        Clear();
        model_ = std::move(model);
        fragments_.clear();
        fragments_.resize((std::max)(maxParticles, 1u));
        for (auto& f : fragments_) {
            f.transform = std::make_unique<WorldTransform>();
            f.transform->Initialize();
        }
    }

    float ModelParticle::Random(float min, float max) {
        if (max < min) std::swap(min, max);
        if (max - min <= 1e-6f) return min;
        std::uniform_real_distribution<float> d(min, max);
        return d(rng_);
    }

    ModelParticle::Fragment& ModelParticle::Acquire() {
        // 空きがあればそれを使う。無ければ一番早く消えるもの(残り時間が一番短いもの)を入れ替える
        Fragment* oldest = &fragments_.front();
        for (auto& f : fragments_) {
            if (!f.alive) return f;
            if (f.life < oldest->life) oldest = &f;
        }
        return *oldest;
    }

    void ModelParticle::Emit(const Vector3& position, const Burst& burst) {
        if (fragments_.empty()) return;
        for (int i = 0; i < burst.count; ++i) {
            Fragment& f = Acquire();

            // 向き: 球の上の一様なランダムな向き
            const float z = Random(-1.0f, 1.0f);
            const float angle = Random(0.0f, 6.28318530718f);
            const float r = std::sqrt((std::max)(0.0f, 1.0f - z * z));
            const Vector3 dir{ r * std::cos(angle), z, r * std::sin(angle) };
            const float speed = Random(burst.speedMin, burst.speedMax);

            f.alive = true;
            f.resting = false;
            f.position = position + dir * Random(0.0f, burst.spawnRadius);
            f.velocity = dir * speed + Vector3{ 0.0f, burst.upward, 0.0f } + burst.inheritVelocity;
            f.rotation = { Random(0.0f, 6.283f), Random(0.0f, 6.283f), Random(0.0f, 6.283f) };
            f.angularVelocity = {
                Random(-burst.spinMax, burst.spinMax),
                Random(-burst.spinMax, burst.spinMax),
                Random(-burst.spinMax, burst.spinMax) };

            const float base = Random(burst.scaleMin, burst.scaleMax);
            const float j = (std::clamp)(burst.scaleJitter, 0.0f, 0.95f);
            f.scale = { base * Random(1.0f - j, 1.0f + j), base * Random(1.0f - j, 1.0f + j), base * Random(1.0f - j, 1.0f + j) };

            const float shade = 1.0f - Random(0.0f, (std::clamp)(burst.colorJitter, 0.0f, 1.0f));
            f.color = { burst.color.x * shade, burst.color.y * shade, burst.color.z * shade, burst.color.w };

            f.maxLife = (std::max)(Random(burst.lifeMin, burst.lifeMax), 0.01f);
            f.life = f.maxLife;
        }
    }

    void ModelParticle::Update(float deltaTime) {
        if (deltaTime <= 0.0f) return;
        const float drag = std::exp(-airDrag_ * deltaTime);
        for (auto& f : fragments_) {
            if (!f.alive) continue;
            f.life -= deltaTime;
            if (f.life <= 0.0f) { f.alive = false; continue; }
            if (f.resting) continue;

            f.velocity.y -= gravity_ * deltaTime;
            f.velocity.x *= drag;
            f.velocity.z *= drag;
            f.position += f.velocity * deltaTime;
            f.rotation += f.angularVelocity * deltaTime;

            // 床: かけらの大きさの半分くらい浮かせた所で跳ね返る
            if (useFloor_) {
                const float halfHeight = 0.5f * (std::min)({ f.scale.x, f.scale.y, f.scale.z });
                const float floor = floorY_ + halfHeight;
                if (f.position.y < floor) {
                    f.position.y = floor;
                    if (f.velocity.y < 0.0f) f.velocity.y = -f.velocity.y * bounce_;
                    f.velocity.x *= floorFriction_;
                    f.velocity.z *= floorFriction_;
                    f.angularVelocity = f.angularVelocity * floorFriction_;
                    // 十分遅くなったら床で止める(ずっと小刻みに跳ね続けないように)
                    if (std::fabs(f.velocity.y) < 0.6f && std::fabs(f.velocity.x) + std::fabs(f.velocity.z) < 0.3f) {
                        f.velocity = { 0.0f, 0.0f, 0.0f };
                        f.resting = true;
                    }
                }
            }
        }
    }

    void ModelParticle::Draw(const Camera& camera, const Light& light) {
        if (!model_) return;

        // モデル自身のマテリアル(色・ライティング・UV)を元に、かけらごとの色を掛ける
        Material base{};
        base.uvTransform = Matrix4x4::MakeIdentity();
        if (const Material* m = model_->GetMaterial()) base = *m;

        for (auto& f : fragments_) {
            if (!f.alive) continue;

            // 寿命の最後(shrinkRatio)で小さくなって消える
            float size = 1.0f;
            const float shrinkTime = f.maxLife * (std::clamp)(shrinkRatio_, 0.0f, 1.0f);
            if (shrinkTime > 0.0f && f.life < shrinkTime) size = f.life / shrinkTime;

            f.transform->translate_ = f.position;
            f.transform->SetRotateEuler(f.rotation);
            f.transform->scale_ = f.scale * size;
            f.transform->TransferMatrix();

            if (!f.materialResource) {
                f.materialResource = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(Material));
                if (!f.materialResource) continue;
                f.materialResource->Map(0, nullptr, reinterpret_cast<void**>(&f.material));
            }
            if (!f.material) continue;
            Material material = base;
            material.color = {
                base.color.x * f.color.x, base.color.y * f.color.y,
                base.color.z * f.color.z, base.color.w * f.color.w };
            *f.material = material;

            model_->DrawWithMaterial(*f.transform, camera, light, f.materialResource->GetGPUVirtualAddress());
        }
    }

    void ModelParticle::Clear() {
        for (auto& f : fragments_) f.alive = false;
    }

    uint32_t ModelParticle::GetAliveCount() const {
        uint32_t n = 0;
        for (const auto& f : fragments_) if (f.alive) ++n;
        return n;
    }

} // namespace EGGEngine
