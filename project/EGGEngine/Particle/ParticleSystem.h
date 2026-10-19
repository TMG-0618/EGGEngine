#pragma once
// ============================================================
// ParticleSystem : シーンの ParticleEmitter / ParticleField を動かして描く (SceneObjectManager が持つ)
//
//   ・Update : エミッターから出す → フィールドと重力で速度を変える → 動かす → 寿命で消す
//              Play 中は実行中のコンポーネント (コードからの Burst / Stop など) を、
//              編集中はシーンデータの設定をそのまま使う (編集中も「Particles」ウィンドウでプレビュー再生できる)
//   ・Draw   : エミッターごとに Particle (インスタンシング描画) へ書き込んで描く
//   ・DrawDebug (エディタのみ) : フィールドの範囲を白い立方体で囲み、種類ごとの流れる線を出す。エミッターの出る形も出す
// ============================================================
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/Component/ParticleComponents.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

namespace EGGEngine {

    class Camera;
    class IEventSink;
    class Particle;
    class SceneData;

    class ParticleSystem {
    public:
        // エディタの「Particles」ウィンドウから変える表示・プレビューの設定 (全シーン共通)
        struct EditorOptions {
            bool previewPlaying = true;     // 編集中もパーティクルを動かす
            float previewSpeed = 1.0f;      // 編集中の再生の速さ
            bool showFields = true;         // フィールドの範囲と流れる線
            bool showEmitters = true;       // エミッターの出る形
            bool onlySelected = false;      // 選択中のオブジェクトだけ表示
            uint32_t selected = 0;          // 選択中のオブジェクト (エディタが毎フレーム入れる)
            bool restartRequested = false;  // 次の Update で最初からやり直す
        };
        static EditorOptions& Options();

        struct Stats { int emitters = 0; int fields = 0; int particles = 0; };

        ParticleSystem();
        ~ParticleSystem();

        void Update(float dt, const SceneData& data, bool playing, IEventSink* events);
        void Draw(const Camera& camera);
        void DrawDebug();
        void Clear();

        Stats GetStats() const;
        // オブジェクトのエミッターが今出しているパーティクルの数 (エディタの一覧用)
        int GetParticleCount(uint32_t objectId) const;

    private:
        struct Particle_ {
            Vector3 position;       // worldSpace : ワールド座標 / そうでなければエミッターからの相対
            Vector3 velocity;
            float age = 0.0f, life = 1.0f;
            float size = 1.0f;      // 大きさの倍率 (ばらつき)
            float rotation = 0.0f, spin = 0.0f;
        };

        struct EmitterState {
            uint32_t objectId = 0;
            ParticleEmitterSettings settings;
            Matrix4x4 world;
            Vector3 origin{ 0.0f, 0.0f, 0.0f };
            std::vector<Particle_> particles;
            float accumulator = 0.0f;
            float time = 0.0f;
            bool started = false;
            bool emitting = true;
            bool seen = false;
            bool visible = true;
            uint32_t random = 1;
            std::unique_ptr<Particle> renderer;
            std::string rendererTexture;
            int rendererMax = 0;
        };

        struct FieldState {
            uint32_t objectId = 0;
            ParticleFieldSettings settings;
            Matrix4x4 world, inverse;
            Vector3 center{ 0.0f, 0.0f, 0.0f };
            Vector3 worldDirection{ 0.0f, 0.0f, 0.0f };
            bool enabled = true;
        };

        void Simulate(EmitterState& e, float dt);
        void Spawn(EmitterState& e, int count);
        // フィールドからの加速度と、抵抗 (Drag) の合計
        void EvaluateFields(const EmitterState& e, const Vector3& worldPos, Vector3& outAccel, float& outDrag) const;
        float FieldWeight(const FieldState& f, const Vector3& local) const;

        void DrawFieldDebug(const FieldState& f);
        void DrawEmitterDebug(const EmitterState& e);

        static float Random01(uint32_t& state);

        std::map<uint64_t, EmitterState> emitters_;     // キー : オブジェクトの id と、そのオブジェクトの中での番号
        std::vector<FieldState> fields_;
        float time_ = 0.0f;         // シミュレーションの時間 (乱流のうねりに使う)
        float debugTime_ = 0.0f;    // 表示の時間 (止めていても線は流れる)

        // Clear で外した描画用の Particle。今のフレームのコマンドリストがまだ参照しているかもしれないので、
        // その場では消さずに、次の Update (前のフレームの GPU の処理が終わった後) で消す
        std::vector<std::unique_ptr<Particle>> retiredRenderers_;
    };

} // namespace EGGEngine
