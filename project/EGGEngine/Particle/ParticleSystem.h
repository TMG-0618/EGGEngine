#pragma once
// ============================================================
// ParticleSystem : シーンの ParticleEmitter / ParticleField を動かして描く (SceneObjectManager が持つ)
//
//   ・Update : エミッターから出す → フィールドと重力で速度を変える → 動かす → 寿命で消す
//              Play 中は実行中のコンポーネント (コードからの Burst / Stop など) を、
//              編集中はシーンデータの設定をそのまま使う (編集中も「Particles」ウィンドウでプレビュー再生できる)
//   ・Draw   : エミッターごとに Particle (インスタンシング描画) へ書き込んで描く
//              (ポストプロセスが有効なら HDR の描画先に描くので、intensity > 1 の粒はブルームでにじむ)
//   ・Mesh の形 : モデルの三角形を面積の比で選び、その中の 1 点から出す (SetModelSource でモデルを借りる)
//   ・DrawDebug (エディタのみ) : フィールドの範囲を白い立方体で囲み、種類ごとの流れる線を出す。エミッターの出る形も出す
// ============================================================
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/Component/ParticleComponents.h"
#include "EGGEngine/Math/Matrix/Matrix4x4/Matrix4x4.h"

struct ModelData;     // MyEngineTypes.h (名前空間の外)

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

        // Mesh の形のエミッターが、モデルの面を読むのに使う (パス → モデルのデータとルートの行列。無ければ nullptr)
        using ModelSource = std::function<const ::ModelData*(const std::string& path, Matrix4x4& root)>;
        void SetModelSource(ModelSource source) { modelSource_ = std::move(source); }
        bool HasModelSource() const { return static_cast<bool>(modelSource_); }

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
            float phase = 0.0f;     // またたきのずれ (粒ごと)
        };

        // モデルの面 : 三角形 (ルートの行列を掛けた、オブジェクトから見た座標) と、面積の累計 (選ぶのに使う)
        struct MeshSurface {
            std::vector<Vector3> positions;     // 3 つで 1 つの三角形
            std::vector<Vector3> normals;
            std::vector<float> cumulativeArea;  // 三角形ごとの、そこまでの面積の合計
            float totalArea = 0.0f;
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
            std::string meshPath;               // Mesh の形 : 出す面のモデル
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
        const MeshSurface* GetSurface(const std::string& path);
        // Mesh の形 : 面の上の 1 点 (ワールド) と面の向き (ワールド)。モデルが無ければ false
        bool SampleSurface(EmitterState& e, Vector3& outPosition, Vector3& outNormal);

        std::map<uint64_t, EmitterState> emitters_;     // キー : オブジェクトの id と、そのオブジェクトの中での番号
        std::vector<FieldState> fields_;
        ModelSource modelSource_;
        std::map<std::string, MeshSurface> surfaces_;   // パス → モデルの面 (一度読んだら取っておく)
        float time_ = 0.0f;         // シミュレーションの時間 (乱流のうねりに使う)
        float debugTime_ = 0.0f;    // 表示の時間 (止めていても線は流れる)

        // Clear で外した描画用の Particle。今のフレームのコマンドリストがまだ参照しているかもしれないので、
        // その場では消さずに、次の Update (前のフレームの GPU の処理が終わった後) で消す
        std::vector<std::unique_ptr<Particle>> retiredRenderers_;
    };

} // namespace EGGEngine
