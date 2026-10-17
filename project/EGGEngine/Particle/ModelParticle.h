#pragma once
// ============================================================
// ModelParticle : 立体のかけら(モデル)を飛び散らせるパーティクル
//
//   陶器が割れたときの破片、岩の砕ける欠片、紙吹雪など、「1つ1つが3Dモデルの小さなかけら」を
//   まとめて出して、重力で落とし、床で跳ねさせ、最後は小さくなって消す。
//   (板ポリゴンの Particle と違い、回転する立体として見える)
//
//   ■使い方
//     #include "EGGEngine/Particle/ModelParticle.h"
//
//     // 初期化(1回)。かけらのモデルと、同時に出せる最大の数
//     shards_ = std::make_unique<EGGEngine::ModelParticle>();
//     shards_->Initialize(EGGEngine::Model::CreateFromOBJ("Shard.obj", "resources/TD2_01/Shard"), 256);
//     shards_->SetFloorY(0.5f);                 // 床の高さ(跳ね返る所)。床を使わないなら SetUseFloor(false)
//
//     // 割れた瞬間
//     EGGEngine::ModelParticle::Burst burst;
//     burst.count = 12;
//     burst.color = item->GetColor();          // かけらの色(モデルの色に掛ける)
//     burst.inheritVelocity = item速度(1秒あたり) * 0.3f;   // 飛んでいた勢いを少し残す
//     shards_->Emit(position, burst);
//
//     // 毎フレーム
//     shards_->Update(deltaTime);              // 秒
//     shards_->Draw(camera, light);
//
//   ■かけらのモデル
//     ・どんなモデルでもよい(小さな破片の形がおすすめ)。モデルの大きさ 1 を基準に、Burst の scale を掛ける
//     ・色は「モデルの色 × Burst の color」。テクスチャが白なら color そのままの色になる
//     ・透明にしたいときは、モデルの BlendMode を kNormal にして color.w を下げる(消えるときは小さくなって消える)
//
//   ■同時に出せる数を超えたら、一番早く消えるかけらから入れ替える(出し損ねない)
// ============================================================
#include <cstdint>
#include <memory>
#include <random>
#include <vector>
#include <wrl.h>
#include <d3d12.h>

#include "EGGEngine/Core/MyEngineTypes.h"
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/Model/Model.h"
#include "EGGEngine/WorldTransform/WorldTransform.h"

namespace EGGEngine {

    class Camera;
    class Light;

    class ModelParticle {
    public:
        // 1回の「パッと散る」の設定。値は全部 1秒あたり / ワールドの単位
        struct Burst {
            int count = 12;                         // かけらの数

            // 飛び出す速さ(この範囲でランダム)。向きは全方向ランダム + upward で上向きに寄せる
            float speedMin = 2.0f;
            float speedMax = 5.0f;
            float upward = 2.5f;                    // 上向きに足す速さ(山なりに飛ぶ)
            Vector3 inheritVelocity{ 0.0f, 0.0f, 0.0f }; // 全員に足す速さ(飛んでいた物の勢いを残すなど)
            float spawnRadius = 0.15f;              // 出る位置のばらつき(中心からの距離)

            // 大きさ(モデルの大きさ 1 に対する倍率。この範囲でランダム)。縦横高さも少しずつ変えて形をばらけさせる
            float scaleMin = 0.08f;
            float scaleMax = 0.18f;
            float scaleJitter = 0.3f;               // 軸ごとの大きさのばらつき(0 = 相似形のまま)

            float lifeMin = 0.8f;                   // 消えるまでの秒数(この範囲でランダム)
            float lifeMax = 1.4f;
            float spinMax = 12.0f;                  // 回転の速さの最大(ラジアン / 秒)

            Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f }; // かけらの色(モデルの色に掛ける)
            float colorJitter = 0.1f;               // 明るさのばらつき(0〜1。かけらごとに少し暗くする)
        };

        ModelParticle() = default;
        ~ModelParticle();
        ModelParticle(const ModelParticle&) = delete;
        ModelParticle& operator=(const ModelParticle&) = delete;

        /// <summary>かけらのモデルと、同時に出せる最大の数を決める</summary>
        void Initialize(std::unique_ptr<Model> model, uint32_t maxParticles = 256);

        /// <summary>position から、かけらを一斉に飛び散らせる</summary>
        void Emit(const Vector3& position, const Burst& burst);

        /// <summary>動かす(deltaTime は秒)</summary>
        void Update(float deltaTime);

        /// <summary>生きているかけらを描く</summary>
        void Draw(const Camera& camera, const Light& light);

        /// <summary>全部消す</summary>
        void Clear();

        // ---- 動きの設定(全部のかけらに共通) ----
        void SetGravity(float gravity) { gravity_ = gravity; }          // 下向きの加速度(既定 18)
        void SetFloorY(float y) { floorY_ = y; }                         // 床の高さ
        void SetUseFloor(bool use) { useFloor_ = use; }                  // 床で跳ねるか(既定 true)
        void SetBounce(float bounce) { bounce_ = bounce; }               // 跳ね返りの強さ(0〜1。既定 0.35)
        void SetFloorFriction(float friction) { floorFriction_ = friction; } // 床に当たったときに横の速さに掛ける(既定 0.6)
        void SetShrinkTime(float ratio) { shrinkRatio_ = ratio; }        // 寿命の最後の何割で小さくなって消えるか(既定 0.3)
        void SetAirDrag(float drag) { airDrag_ = drag; }                 // 空気抵抗(1秒あたりに減る割合。既定 0.5)

        uint32_t GetAliveCount() const;
        uint32_t GetMaxParticles() const { return static_cast<uint32_t>(fragments_.size()); }
        Model* GetModel() const { return model_.get(); }

    private:
        struct Fragment {
            bool alive = false;
            Vector3 position{};
            Vector3 velocity{};
            Vector3 rotation{};
            Vector3 angularVelocity{};
            Vector3 scale{ 1.0f, 1.0f, 1.0f };
            Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
            float life = 0.0f;          // 残りの秒数
            float maxLife = 1.0f;
            bool resting = false;       // 床で止まった
            std::unique_ptr<WorldTransform> transform;
            Microsoft::WRL::ComPtr<ID3D12Resource> materialResource;
            Material* material = nullptr;
        };

        Fragment& Acquire();
        float Random(float min, float max);

        std::unique_ptr<Model> model_;
        std::vector<Fragment> fragments_;
        std::mt19937 rng_{ std::random_device{}() };

        float gravity_ = 18.0f;
        float floorY_ = 0.0f;
        bool useFloor_ = true;
        float bounce_ = 0.35f;
        float floorFriction_ = 0.6f;
        float shrinkRatio_ = 0.3f;
        float airDrag_ = 0.5f;
    };

} // namespace EGGEngine
