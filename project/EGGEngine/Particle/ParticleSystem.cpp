#include "EGGEngine/Particle/ParticleSystem.h"

#include <algorithm>
#include <cmath>

#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/LineRenderer/LineRenderer.h"
#include "EGGEngine/Particle/Particle.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/SceneData/SceneMath.h"

namespace EGGEngine {

    namespace {
        constexpr float kPi = 3.14159265358979f;
        constexpr int kMaxParticlesLimit = 8192;

        Vector3 SafeNormalize(const Vector3& v, const Vector3& fallback) {
            const float length = Vector3::Length(v);
            return length > 1e-6f ? v / length : fallback;
        }

        // v に垂直な 2 本の向き
        void Basis(const Vector3& v, Vector3& u, Vector3& w) {
            const Vector3 helper = std::fabs(v.y) < 0.9f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
            u = SafeNormalize(Vector3::Cross(helper, v), Vector3{ 1.0f, 0.0f, 0.0f });
            w = Vector3::Cross(v, u);
        }

        Vector4 Lerp4(const Vector4& a, const Vector4& b, float t) {
            return Vector4{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
        }

        // 番号から 0 〜 1 の決まった乱数 (表示用。毎フレーム同じ値になる)
        float Hash01(uint32_t n) {
            n = (n << 13U) ^ n;
            n = n * (n * n * 15731U + 789221U) + 1376312589U;
            return static_cast<float>(n & 0x7fffffffU) / static_cast<float>(0x7fffffff);
        }

        // 乱流 : 場所と時間で滑らかに向きが変わる力 (sin を重ねた簡単なうねり)
        Vector3 TurbulenceFlow(const Vector3& p, float frequency, float time) {
            const float f = (std::max)(frequency, 0.01f);
            const float x = p.x * f, y = p.y * f, z = p.z * f;
            return Vector3{
                std::sin(y * 1.7f + time * 0.9f) + std::sin(z * 2.3f - time * 1.3f + 1.1f),
                std::sin(z * 1.9f + time * 1.1f + 2.3f) + std::sin(x * 2.1f - time * 0.7f),
                std::sin(x * 1.5f + time * 1.2f + 4.1f) + std::sin(y * 2.5f - time * 1.0f + 0.7f) } * 0.5f;
        }

        // 一時的に作るコンポーネントで、シーンデータ (JSON) から設定を読む
        ParticleEmitterSettings ReadEmitter(const nlohmann::json& params) {
            ParticleEmitterSettings s;
            JsonReadVisitor reader(params);
            ReflectEmitterSettings(reader, s);
            return s;
        }
        ParticleFieldSettings ReadField(const nlohmann::json& params) {
            ParticleFieldSettings s;
            JsonReadVisitor reader(params);
            ReflectFieldSettings(reader, s);
            return s;
        }

        // ---- デバッグ表示の色 ----
        const Vector4 kBoxColor{ 1.0f, 1.0f, 1.0f, 0.9f };
        const Vector4 kEmitterColor{ 1.0f, 0.85f, 0.3f, 0.9f };
        constexpr float kStreakAlpha[4] = { 0.15f, 0.35f, 0.6f, 0.9f };    // 線の尻尾 → 先頭 (色の数を減らして描画をまとめる)
        constexpr float kStreakThickness = 2.0f;

        // 線 (点の並び) を、尻尾ほど薄く描く。inside が false の点で途切れる
        void DrawStreak(LineRenderer* lines, const std::vector<Vector3>& points, const std::vector<bool>& inside) {
            const size_t n = points.size();
            for (size_t i = 0; i + 1 < n; ++i) {
                if (!inside[i] || !inside[i + 1]) continue;
                const float t = static_cast<float>(i + 1) / static_cast<float>(n - 1);     // 0 = 先頭、1 = 尻尾
                const int level = (std::clamp)(3 - static_cast<int>(t * 4.0f), 0, 3);
                lines->AddLine(points[i], points[i + 1], Vector4{ 1.0f, 1.0f, 1.0f, kStreakAlpha[level] }, kStreakThickness);
            }
        }
    }

    ParticleSystem::EditorOptions& ParticleSystem::Options() {
        static EditorOptions options;
        return options;
    }

    ParticleSystem::ParticleSystem() = default;
    ParticleSystem::~ParticleSystem() = default;

    void ParticleSystem::Clear() {
        // Play / Stop のボタン (ImGui) から呼ばれると、このフレームのパーティクル描画の命令が
        // もうコマンドリストに積まれている。描画用のバッファはすぐには消さず、次の Update まで取っておく
        for (auto& [key, e] : emitters_) {
            if (e.renderer) retiredRenderers_.push_back(std::move(e.renderer));
        }
        emitters_.clear();
        fields_.clear();
        surfaces_.clear();      // モデルを描き直したときに読み直せるように
        time_ = 0.0f;
    }

    float ParticleSystem::Random01(uint32_t& state) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return static_cast<float>(state & 0xffffffU) / static_cast<float>(0x1000000);
    }

    // ============================================================
    // Update
    // ============================================================
    void ParticleSystem::Update(float dt, const SceneData& data, bool playing, IEventSink* events) {
        // 前のフレームで外した描画用のバッファを消す (前のフレームの GPU の処理は終わっている)
        retiredRenderers_.clear();

        EditorOptions& options = Options();
        debugTime_ += (std::max)(dt, 0.0f);
        if (options.restartRequested) {
            options.restartRequested = false;
            emitters_.clear();
        }
        // 編集中はプレビューの設定で動かす (止めているときは 0)
        const float simDt = playing ? dt : (options.previewPlaying ? dt * (std::max)(options.previewSpeed, 0.0f) : 0.0f);
        time_ += simDt;

        // ---- フィールドを集める ----
        fields_.clear();
        for (auto& [key, e] : emitters_) e.seen = false;
        for (const auto& o : data.objects) {
            const bool active = data.IsActiveInHierarchy(o);
            if (playing && !active) continue;
            int emitterIndex = 0, fieldIndex = 0;
            const std::vector<Component*>* runtime = (playing && events) ? events->GetComponents(o.id) : nullptr;
            // 実行中のコンポーネントの中から、n 番目の型 T を探す
            auto findRuntime = [&](auto* typeTag, int nth) -> decltype(typeTag) {
                using T = std::remove_pointer_t<decltype(typeTag)>;
                if (!runtime) return nullptr;
                int count = 0;
                for (Component* c : *runtime) {
                    if (auto* found = dynamic_cast<T*>(c)) { if (count++ == nth) return found; }
                }
                return nullptr;
            };
            for (const ComponentData& cd : o.components) {
                if (cd.type == "ParticleField") {
                    FieldState f;
                    f.objectId = o.id;
                    if (auto* comp = findRuntime(static_cast<ParticleFieldComponent*>(nullptr), fieldIndex)) {
                        f.settings = comp->Settings();
                        f.enabled = comp->IsEnabled();
                    } else {
                        f.settings = ReadField(cd.params);
                    }
                    ++fieldIndex;
                    f.world = ComputeWorldMatrix(data, o);
                    f.inverse = Matrix4x4::Inverse(f.world);
                    f.center = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, f.world);
                    const Vector3 dir = SafeNormalize(f.settings.direction, Vector3{ 0.0f, 1.0f, 0.0f });
                    f.worldDirection = f.settings.localSpace ? SafeNormalize(Matrix4x4::TransformNormal(dir, f.world), dir) : dir;
                    fields_.push_back(f);
                } else if (cd.type == "ParticleEmitter") {
                    const uint64_t key = (static_cast<uint64_t>(o.id) << 8) | static_cast<uint64_t>(emitterIndex & 0xff);
                    EmitterState& e = emitters_[key];
                    if (e.objectId == 0) { e.objectId = o.id; e.random = static_cast<uint32_t>(key * 2654435761ULL) | 1U; }
                    e.seen = true;
                    e.visible = active || !playing;
                    if (auto* comp = findRuntime(static_cast<ParticleEmitterComponent*>(nullptr), emitterIndex)) {
                        e.settings = comp->Settings();
                        e.emitting = comp->IsEmitting();
                        if (comp->TakeClear()) e.particles.clear();
                        if (comp->TakeRestart()) { e.started = false; e.time = 0.0f; e.accumulator = 0.0f; }
                        if (const int burst = comp->TakeBurst(); burst > 0) {
                            e.meshPath = e.settings.shape == "Mesh" ? (e.settings.meshModel.empty() ? o.modelPath : e.settings.meshModel) : std::string();
                            if (!e.meshPath.empty()) GetSurface(e.meshPath);
                            e.world = ComputeWorldMatrix(data, o);
                            e.origin = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, e.world);
                            Spawn(e, burst);
                        }
                    } else {
                        e.settings = ReadEmitter(cd.params);
                        e.emitting = true;      // 編集中のプレビューはいつも出す
                    }
                    ++emitterIndex;
                    // Mesh の形 : 出す面のモデル (空ならこのオブジェクトのモデル)。面はここで読んでおく (Draw の中で読まない)
                    e.meshPath = e.settings.shape == "Mesh" ? (e.settings.meshModel.empty() ? o.modelPath : e.settings.meshModel) : std::string();
                    if (!e.meshPath.empty()) GetSurface(e.meshPath);
                    e.world = ComputeWorldMatrix(data, o);
                    e.origin = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, e.world);
                    // 描画用の Particle (テクスチャの読み込みを含む) は、描画が始まる前のここで作っておく。
                    // Draw の中で作ると、テクスチャの読み込み (ExecuteCommandsImmediately) が
                    // 描画途中のコマンドリストを実行・リセットしてしまい、ディスクリプタヒープなどが外れて落ちる
                    {
                        const int maxCount = (std::clamp)(e.settings.maxParticles, 1, kMaxParticlesLimit);
                        if (!e.renderer || e.rendererTexture != e.settings.texture || e.rendererMax < maxCount) {
                            e.renderer = Particle::Create(static_cast<uint32_t>(maxCount), e.settings.texture);
                            e.rendererTexture = e.settings.texture;
                            e.rendererMax = maxCount;
                        }
                    }
                }
            }
        }
        // 消えたエミッターを片付ける
        for (auto it = emitters_.begin(); it != emitters_.end();) {
            if (!it->second.seen) it = emitters_.erase(it); else ++it;
        }

        if (simDt <= 0.0f) return;
        for (auto& [key, e] : emitters_) Simulate(e, simDt);
    }

    void ParticleSystem::Simulate(EmitterState& e, float dt) {
        ParticleEmitterSettings& s = e.settings;
        const int maxCount = (std::clamp)(s.maxParticles, 1, kMaxParticlesLimit);

        // ---- 出す ----
        if (!e.started) {
            e.started = true;
            e.time = 0.0f;
            e.accumulator = 0.0f;
            if (e.emitting && s.burst > 0) Spawn(e, s.burst);
        }
        e.time += dt;
        const bool withinDuration = s.loop || e.time <= (std::max)(s.duration, 0.0f);
        if (e.emitting && withinDuration && s.rate > 0.0f) {
            e.accumulator += s.rate * dt;
            const int count = static_cast<int>(e.accumulator);
            if (count > 0) {
                e.accumulator -= static_cast<float>(count);
                Spawn(e, count);
            }
        }
        if (static_cast<int>(e.particles.size()) > maxCount) e.particles.resize(maxCount);

        // ---- 動かす ----
        for (Particle_& p : e.particles) {
            p.age += dt;
            if (p.age >= p.life) continue;
            const Vector3 worldPos = s.worldSpace ? p.position : e.origin + p.position;
            Vector3 accel = s.gravity;
            float drag = (std::max)(s.drag, 0.0f);
            if (s.useFields && !fields_.empty()) {
                Vector3 fieldAccel{ 0.0f, 0.0f, 0.0f };
                float fieldDrag = 0.0f;
                EvaluateFields(e, worldPos, fieldAccel, fieldDrag);
                accel = accel + fieldAccel;
                drag += fieldDrag;
            }
            p.velocity = p.velocity + accel * dt;
            if (drag > 0.0f) p.velocity = p.velocity * std::exp(-drag * dt);
            p.position = p.position + p.velocity * dt;
            p.rotation += p.spin * dt;
        }
        e.particles.erase(std::remove_if(e.particles.begin(), e.particles.end(),
            [](const Particle_& p) { return p.age >= p.life; }), e.particles.end());
    }

    void ParticleSystem::Spawn(EmitterState& e, int count) {
        const ParticleEmitterSettings& s = e.settings;
        const int maxCount = (std::clamp)(s.maxParticles, 1, kMaxParticlesLimit);
        const Vector3 baseDir = SafeNormalize(Matrix4x4::TransformNormal(SafeNormalize(s.direction, Vector3{ 0.0f, 1.0f, 0.0f }), e.world),
            Vector3{ 0.0f, 1.0f, 0.0f });
        Vector3 u, w;
        Basis(baseDir, u, w);
        const float spread = (std::clamp)(s.spread, 0.0f, 180.0f) * (kPi / 180.0f);
        const bool mesh = s.shape == "Mesh";
        const float normalWeight = (std::clamp)(s.normalDirection, 0.0f, 1.0f);
        for (int i = 0; i < count && static_cast<int>(e.particles.size()) < maxCount; ++i) {
            Particle_ p;
            // ---- Mesh : モデルの面の上の 1 点から、面の向き (と direction を混ぜた向き) に出す ----
            Vector3 surfacePos, surfaceNormal;
            if (mesh && SampleSurface(e, surfacePos, surfaceNormal)) {
                p.position = s.worldSpace ? surfacePos : surfacePos - e.origin;
                const Vector3 center = SafeNormalize(baseDir * (1.0f - normalWeight) + surfaceNormal * normalWeight, baseDir);
                Vector3 mu, mw;
                Basis(center, mu, mw);
                const float cosT = 1.0f - Random01(e.random) * (1.0f - std::cos(spread));
                const float sinT = std::sqrt((std::max)(0.0f, 1.0f - cosT * cosT));
                const float ph = Random01(e.random) * 2.0f * kPi;
                const Vector3 d = center * cosT + mu * (sinT * std::cos(ph)) + mw * (sinT * std::sin(ph));
                p.velocity = d * (s.speedMin + (s.speedMax - s.speedMin) * Random01(e.random));
                p.life = (std::max)(0.01f, s.lifeMin + (s.lifeMax - s.lifeMin) * Random01(e.random));
                p.size = 1.0f + ((Random01(e.random) * 2.0f - 1.0f) * (std::clamp)(s.sizeRandom, 0.0f, 1.0f));
                p.rotation = Random01(e.random) * 2.0f * kPi;
                p.spin = (s.spinMin + (s.spinMax - s.spinMin) * Random01(e.random)) * (kPi / 180.0f);
                p.phase = Random01(e.random) * 2.0f * kPi;
                e.particles.push_back(p);
                continue;
            }
            // ---- 出る場所 (エミッターのローカル → ワールド) ----
            Vector3 local{ 0.0f, 0.0f, 0.0f };
            const Vector3 half = s.shapeSize * 0.5f;
            if (s.shape == "Box") {
                local = Vector3{ (Random01(e.random) * 2.0f - 1.0f) * half.x, (Random01(e.random) * 2.0f - 1.0f) * half.y, (Random01(e.random) * 2.0f - 1.0f) * half.z };
            } else if (s.shape == "Sphere") {
                Vector3 d{ Random01(e.random) * 2.0f - 1.0f, Random01(e.random) * 2.0f - 1.0f, Random01(e.random) * 2.0f - 1.0f };
                d = SafeNormalize(d, Vector3{ 0.0f, 1.0f, 0.0f });
                // 厚み : 内側の半径 (1 - thickness) から外側までに、体積が同じ割合で散らばるように
                const float inner = 1.0f - (std::clamp)(s.radiusThickness, 0.0f, 1.0f);
                const float inner3 = inner * inner * inner;
                local = d * (half.x * std::cbrt(inner3 + (1.0f - inner3) * Random01(e.random)));
            } else if (s.shape == "Circle") {
                const float a = Random01(e.random) * 2.0f * kPi;
                const float inner = 1.0f - (std::clamp)(s.radiusThickness, 0.0f, 1.0f);
                const float r = half.x * std::sqrt(inner * inner + (1.0f - inner * inner) * Random01(e.random));
                local = Vector3{ std::cos(a) * r, 0.0f, std::sin(a) * r };
            }
            const Vector3 worldPos = Matrix4x4::Transform(local, e.world);
            p.position = s.worldSpace ? worldPos : worldPos - e.origin;
            // ---- 向き (円錐の中でばらつかせる) ----
            const float cosTheta = 1.0f - Random01(e.random) * (1.0f - std::cos(spread));
            const float sinTheta = std::sqrt((std::max)(0.0f, 1.0f - cosTheta * cosTheta));
            const float phi = Random01(e.random) * 2.0f * kPi;
            const Vector3 dir = baseDir * cosTheta + u * (sinTheta * std::cos(phi)) + w * (sinTheta * std::sin(phi));
            const float speed = s.speedMin + (s.speedMax - s.speedMin) * Random01(e.random);
            p.velocity = dir * speed;
            p.life = (std::max)(0.01f, s.lifeMin + (s.lifeMax - s.lifeMin) * Random01(e.random));
            p.size = 1.0f + ((Random01(e.random) * 2.0f - 1.0f) * (std::clamp)(s.sizeRandom, 0.0f, 1.0f));
            p.rotation = Random01(e.random) * 2.0f * kPi;
            p.spin = (s.spinMin + (s.spinMax - s.spinMin) * Random01(e.random)) * (kPi / 180.0f);
            p.phase = Random01(e.random) * 2.0f * kPi;
            e.particles.push_back(p);
        }
    }

    // ============================================================
    // Mesh の形 : モデルの面
    // ============================================================
    const ParticleSystem::MeshSurface* ParticleSystem::GetSurface(const std::string& path) {
        if (path.empty()) return nullptr;
        auto it = surfaces_.find(path);
        if (it != surfaces_.end()) return it->second.totalArea > 0.0f ? &it->second : nullptr;
        MeshSurface& surface = surfaces_[path];         // 読めなかったときも空で覚えておく (毎フレーム読みに行かない)
        if (!modelSource_) { surfaces_.erase(path); return nullptr; }
        Matrix4x4 root = Matrix4x4::MakeIdentity();
        const ::ModelData* model = modelSource_(path, root);
        if (!model) return nullptr;
        for (const MeshData& m : model->meshes) {
            for (size_t i = 0; i + 2 < m.vertices.size(); i += 3) {
                Vector3 p[3], n[3];
                for (int k = 0; k < 3; ++k) {
                    const VertexData& v = m.vertices[i + k];
                    p[k] = Matrix4x4::Transform(Vector3{ v.position.x, v.position.y, v.position.z }, root);
                    n[k] = SafeNormalize(Matrix4x4::TransformNormal(v.normal, root), Vector3{ 0.0f, 0.0f, 0.0f });
                }
                const float area = Vector3::Length(Vector3::Cross(p[1] - p[0], p[2] - p[0])) * 0.5f;
                if (!(area > 1e-10f)) continue;
                // 法線の無いモデルは、面の向きを使う
                const Vector3 faceNormal = SafeNormalize(Vector3::Cross(p[1] - p[0], p[2] - p[0]), Vector3{ 0.0f, 1.0f, 0.0f });
                for (int k = 0; k < 3; ++k) {
                    surface.positions.push_back(p[k]);
                    surface.normals.push_back(Vector3::Length(n[k]) > 0.5f ? n[k] : faceNormal);
                }
                surface.totalArea += area;
                surface.cumulativeArea.push_back(surface.totalArea);
            }
        }
        return surface.totalArea > 0.0f ? &surface : nullptr;
    }

    bool ParticleSystem::SampleSurface(EmitterState& e, Vector3& outPosition, Vector3& outNormal) {
        const MeshSurface* surface = GetSurface(e.meshPath);
        if (!surface) return false;
        // 面積の比で三角形を選ぶ (大きい面ほどたくさん出る = どこも同じ密度)
        const float pick = Random01(e.random) * surface->totalArea;
        const size_t tri = (std::min)(static_cast<size_t>(std::upper_bound(surface->cumulativeArea.begin(), surface->cumulativeArea.end(), pick)
            - surface->cumulativeArea.begin()), surface->cumulativeArea.size() - 1);
        // 三角形の中の一様な 1 点 (重心座標)
        const float r1 = std::sqrt(Random01(e.random)), r2 = Random01(e.random);
        const float a = 1.0f - r1, b = r1 * (1.0f - r2), c = r1 * r2;
        const Vector3* p = &surface->positions[tri * 3];
        const Vector3* n = &surface->normals[tri * 3];
        const Vector3 local = p[0] * a + p[1] * b + p[2] * c;
        const Vector3 localNormal = n[0] * a + n[1] * b + n[2] * c;
        outPosition = Matrix4x4::Transform(local, e.world);
        outNormal = SafeNormalize(Matrix4x4::TransformNormal(localNormal, e.world), Vector3{ 0.0f, 1.0f, 0.0f });
        return true;
    }

    // ============================================================
    // フィールド
    // ============================================================
    float ParticleSystem::FieldWeight(const FieldState& f, const Vector3& local) const {
        const Vector3 half = f.settings.size * 0.5f;
        if (std::fabs(local.x) > half.x || std::fabs(local.y) > half.y || std::fabs(local.z) > half.z) return 0.0f;
        const float falloff = (std::clamp)(f.settings.falloff, 0.0f, 1.0f);
        if (falloff <= 0.0f) return 1.0f;
        // 縁までの近さ (0 = 縁、1 = 中心) で弱める
        auto edge = [&](float v, float h) { return h > 1e-5f ? 1.0f - std::fabs(v) / h : 1.0f; };
        const float nearest = (std::min)({ edge(local.x, half.x), edge(local.y, half.y), edge(local.z, half.z) });
        return (std::clamp)(nearest / falloff, 0.0f, 1.0f);
    }

    void ParticleSystem::EvaluateFields(const EmitterState& e, const Vector3& worldPos, Vector3& outAccel, float& outDrag) const {
        for (const FieldState& f : fields_) {
            if (!f.enabled) continue;
            if (!e.settings.fieldGroup.empty() && !f.settings.group.empty() && e.settings.fieldGroup != f.settings.group) continue;
            if (!e.settings.fieldGroup.empty() && f.settings.group.empty()) { /* グループ指定のエミッターにも、グループ無しのフィールドは効く */ }
            const Vector3 local = Matrix4x4::Transform(worldPos, f.inverse);
            const float weight = FieldWeight(f, local);
            if (weight <= 0.0f) continue;
            const float strength = f.settings.strength * weight;
            const std::string& type = f.settings.type;
            if (type == "Acceleration") {
                outAccel = outAccel + f.worldDirection * strength;
            } else if (type == "Attract" || type == "Repel") {
                const Vector3 toCenter = SafeNormalize(f.center - worldPos, Vector3{ 0.0f, 0.0f, 0.0f });
                outAccel = outAccel + toCenter * (type == "Attract" ? strength : -strength);
            } else if (type == "Vortex") {
                const Vector3 axis = f.worldDirection;
                const Vector3 offset = worldPos - f.center;
                const Vector3 radial = offset - axis * Vector3::Dot(offset, axis);
                const Vector3 tangent = SafeNormalize(Vector3::Cross(axis, radial), Vector3{ 0.0f, 0.0f, 0.0f });
                outAccel = outAccel + tangent * strength - SafeNormalize(radial, Vector3{ 0.0f, 0.0f, 0.0f }) * (f.settings.vortexPull * weight);
            } else if (type == "Drag") {
                outDrag += (std::max)(strength, 0.0f);
            } else if (type == "Turbulence") {
                const Vector3 flow = TurbulenceFlow(local, f.settings.frequency, time_);
                outAccel = outAccel + Matrix4x4::TransformNormal(flow, f.world) * strength;
            }
        }
    }

    // ============================================================
    // Draw
    // ============================================================
    void ParticleSystem::Draw(const Camera& camera) {
        static std::vector<Particle::Instance> instances;
        for (auto& [key, e] : emitters_) {
            if (!e.visible || e.particles.empty()) continue;
            const ParticleEmitterSettings& s = e.settings;
            const int maxCount = (std::clamp)(s.maxParticles, 1, kMaxParticlesLimit);
            // 描画用の Particle は Update で作る (ここで作るとテクスチャの読み込みが描画途中のコマンドリストを壊す)。
            // まだ用意できていなければ、このフレームは描かない
            if (!e.renderer || e.rendererTexture != s.texture || e.rendererMax < maxCount) continue;
            instances.clear();
            const float twinkle = (std::clamp)(s.twinkle, 0.0f, 1.0f);
            const float intensity = (std::max)(s.intensity, 0.0f);
            for (const Particle_& p : e.particles) {
                const float t = (std::clamp)(p.age / p.life, 0.0f, 1.0f);
                Particle::Instance inst;
                inst.position = s.worldSpace ? p.position : e.origin + p.position;
                // またたき : 粒ごとにずらした sin で、明るさと大きさを揺らす (2 つの速さを重ねて、規則的に見えないように)
                float flicker = 1.0f;
                if (twinkle > 0.0f) {
                    const float w = s.twinkleSpeed * 2.0f * kPi;
                    const float wave = 0.5f + 0.5f * std::sin(p.phase + p.age * w) * std::sin(p.phase * 1.7f + p.age * w * 0.37f + 1.3f);
                    flicker = 1.0f - twinkle + twinkle * 2.0f * wave;     // 平均はだいたい 1 のまま
                }
                inst.size = (std::max)(0.0f, (s.sizeStart + (s.sizeEnd - s.sizeStart) * t) * p.size * (0.75f + 0.25f * flicker));
                inst.rotation = p.rotation;
                inst.color = Lerp4(s.colorStart, s.colorEnd, t);
                const float glow = intensity * flicker;
                inst.color.x *= glow; inst.color.y *= glow; inst.color.z *= glow;
                instances.push_back(inst);
            }
            e.renderer->SetAdditiveBlend(s.blend != "Alpha");
            e.renderer->SetAlphaFromTextureBrightness(s.alphaFromBrightness);
            e.renderer->SetInstances(camera, instances.data(), static_cast<uint32_t>(instances.size()));
            e.renderer->Draw();
        }
    }

    ParticleSystem::Stats ParticleSystem::GetStats() const {
        Stats stats;
        stats.emitters = static_cast<int>(emitters_.size());
        stats.fields = static_cast<int>(fields_.size());
        for (const auto& [key, e] : emitters_) stats.particles += static_cast<int>(e.particles.size());
        return stats;
    }

    int ParticleSystem::GetParticleCount(uint32_t objectId) const {
        int count = 0;
        for (const auto& [key, e] : emitters_) if (e.objectId == objectId) count += static_cast<int>(e.particles.size());
        return count;
    }

    // ============================================================
    // デバッグ表示 (エディタ)
    // ============================================================
    void ParticleSystem::DrawDebug() {
#ifdef EGG_EDITOR
        const EditorOptions& options = Options();
        if (options.showFields) {
            for (const FieldState& f : fields_) {
                if (options.onlySelected && f.objectId != options.selected) continue;
                DrawFieldDebug(f);
            }
        }
        if (options.showEmitters) {
            for (const auto& [key, e] : emitters_) {
                if (options.onlySelected && e.objectId != options.selected) continue;
                DrawEmitterDebug(e);
            }
        }
#endif
    }

    void ParticleSystem::DrawFieldDebug(const FieldState& f) {
        LineRenderer* lines = LineRenderer::GetInstance();
        const ParticleFieldSettings& s = f.settings;
        const Vector3 half = s.size * 0.5f;
        // 範囲 : 白い立方体
        lines->AddBox(f.world, Vector3{ 0.0f, 0.0f, 0.0f }, s.size, kBoxColor, f.objectId == Options().selected ? 2.5f : 1.5f);
        if (!s.showEffect || !f.enabled) return;

        auto inside = [&](const Vector3& p) {
            return std::fabs(p.x) <= half.x + 1e-4f && std::fabs(p.y) <= half.y + 1e-4f && std::fabs(p.z) <= half.z + 1e-4f;
        };
        auto extentAlong = [&](const Vector3& d) {     // 箱を d の向きに見たときの半分の長さ
            return std::fabs(d.x) * half.x + std::fabs(d.y) * half.y + std::fabs(d.z) * half.z;
        };
        const float t = debugTime_;
        const float minHalf = (std::max)((std::min)({ half.x, half.y, half.z }), 0.05f);
        const float volume = (std::max)(half.x * half.y * half.z * 8.0f, 0.01f);
        const int streakCount = (std::clamp)(static_cast<int>(6.0f + volume * 1.5f), 8, 28);
        constexpr int kPoints = 10;
        std::vector<Vector3> points(kPoints);
        std::vector<bool> in(kPoints);
        auto toWorld = [&](const Vector3& local) { return Matrix4x4::Transform(local, f.world); };
        // 向き (ローカル)
        const Vector3 localDir = SafeNormalize(s.localSpace ? s.direction : Matrix4x4::TransformNormal(f.worldDirection, f.inverse),
            Vector3{ 0.0f, 1.0f, 0.0f });
        const float speedScale = (std::clamp)(std::fabs(s.strength) * 0.35f, 0.4f, 5.0f);

        if (s.type == "Acceleration") {
            // 風 : 力の向きに、なめらかな白い線が流れていく
            Vector3 u, w;
            Basis(localDir, u, w);
            const float length = extentAlong(localDir) * 2.0f;
            const float eu = extentAlong(u), ew = extentAlong(w);
            const float tail = length * 0.35f;
            const float sign = s.strength >= 0.0f ? 1.0f : -1.0f;
            const Vector3 dir = localDir * sign;
            for (int i = 0; i < streakCount; ++i) {
                const float r1 = Hash01(i * 3 + 1), r2 = Hash01(i * 3 + 2), r3 = Hash01(i * 3 + 3);
                const Vector3 offset = u * ((r1 * 2.0f - 1.0f) * eu * 0.92f) + w * ((r2 * 2.0f - 1.0f) * ew * 0.92f);
                const float speed = speedScale * (0.7f + 0.6f * r3);
                const float cycle = length + tail;
                const float head = std::fmod(t * speed + r3 * cycle, cycle) - length * 0.5f;
                for (int j = 0; j < kPoints; ++j) {
                    const float along = head - tail * (static_cast<float>(j) / (kPoints - 1));
                    const float wobble = std::sin(along * 2.2f + t * 1.4f + r1 * 6.28f) * minHalf * 0.08f;
                    const Vector3 local = dir * along + offset + w * wobble;
                    points[j] = toWorld(local);
                    in[j] = inside(local);
                }
                DrawStreak(lines, points, in);
            }
        } else if (s.type == "Attract" || s.type == "Repel") {
            // 吸い寄せ / はじく : 箱の縁から中心へ (中心から外へ) 線が走る
            const bool attract = s.type == "Attract";
            for (int i = 0; i < streakCount; ++i) {
                const float r1 = Hash01(i * 5 + 11), r2 = Hash01(i * 5 + 12), r3 = Hash01(i * 5 + 13);
                const float z = r1 * 2.0f - 1.0f, a = r2 * 2.0f * kPi, rr = std::sqrt((std::max)(0.0f, 1.0f - z * z));
                const Vector3 d{ rr * std::cos(a), z, rr * std::sin(a) };
                // 箱の面までの距離
                float reach = 1e9f;
                if (std::fabs(d.x) > 1e-5f) reach = (std::min)(reach, half.x / std::fabs(d.x));
                if (std::fabs(d.y) > 1e-5f) reach = (std::min)(reach, half.y / std::fabs(d.y));
                if (std::fabs(d.z) > 1e-5f) reach = (std::min)(reach, half.z / std::fabs(d.z));
                const float phase = std::fmod(t * speedScale * 0.6f / (std::max)(reach, 0.1f) + r3, 1.0f);
                const float headR = attract ? reach * (1.0f - phase) : reach * phase;
                const float tail = reach * 0.4f;
                for (int j = 0; j < kPoints; ++j) {
                    const float k = static_cast<float>(j) / (kPoints - 1);
                    const float r = attract ? headR + tail * k : headR - tail * k;
                    const Vector3 local = d * (std::clamp)(r, 0.0f, reach);
                    points[j] = toWorld(local);
                    in[j] = r >= 0.0f && r <= reach;
                }
                DrawStreak(lines, points, in);
            }
        } else if (s.type == "Vortex") {
            // 渦 : 軸のまわりを弧が回る
            Vector3 u, w;
            Basis(localDir, u, w);
            const float axisHalf = extentAlong(localDir);
            const float radiusMax = (std::min)(extentAlong(u), extentAlong(w));
            const float sign = s.strength >= 0.0f ? 1.0f : -1.0f;
            const int rings = (std::clamp)(streakCount / 2, 5, 14);
            for (int i = 0; i < rings; ++i) {
                const float r1 = Hash01(i * 7 + 21), r2 = Hash01(i * 7 + 22), r3 = Hash01(i * 7 + 23);
                const float radius = radiusMax * (0.25f + 0.7f * r1);
                const float height = (r2 * 2.0f - 1.0f) * axisHalf * 0.85f;
                const float angularSpeed = speedScale / (std::max)(radius, 0.1f);
                const float headAngle = sign * (t * angularSpeed + r3 * 6.28f);
                constexpr float kArc = 1.8f;      // 弧の長さ (ラジアン)
                for (int j = 0; j < kPoints; ++j) {
                    const float k = static_cast<float>(j) / (kPoints - 1);
                    const float angle = headAngle - sign * kArc * k;
                    const float rr = radius * (1.0f + 0.25f * k * (s.vortexPull > 0.0f ? 1.0f : 0.0f));    // 吸い込みがあると螺旋に
                    const Vector3 local = localDir * height + u * (std::cos(angle) * rr) + w * (std::sin(angle) * rr);
                    points[j] = toWorld(local);
                    in[j] = inside(local);
                }
                DrawStreak(lines, points, in);
            }
        } else if (s.type == "Drag") {
            // 抵抗 : 走り出した短い線が、すぐに減速して止まる
            for (int i = 0; i < streakCount; ++i) {
                const float r1 = Hash01(i * 11 + 31), r2 = Hash01(i * 11 + 32), r3 = Hash01(i * 11 + 33);
                const Vector3 start{ (r1 * 2.0f - 1.0f) * half.x * 0.8f, (r2 * 2.0f - 1.0f) * half.y * 0.8f, (r3 * 2.0f - 1.0f) * half.z * 0.8f };
                const float a = Hash01(i * 11 + 34) * 2.0f * kPi;
                const Vector3 d{ std::cos(a), 0.0f, std::sin(a) };
                const float phase = std::fmod(t * 0.5f + r1, 1.0f);
                const float travel = minHalf * 0.8f * (1.0f - std::exp(-5.0f * phase));     // 減速していく
                const float speedNow = std::exp(-5.0f * phase);                              // 今の速さ (線の長さに使う)
                for (int j = 0; j < kPoints; ++j) {
                    const float k = static_cast<float>(j) / (kPoints - 1);
                    const Vector3 local = start + d * (travel - minHalf * 0.5f * speedNow * k);
                    points[j] = toWorld(local);
                    in[j] = inside(local);
                }
                DrawStreak(lines, points, in);
            }
        } else if (s.type == "Turbulence") {
            // 乱流 : うねりに沿って線が流れる
            const float step = minHalf * 0.12f;
            for (int i = 0; i < streakCount; ++i) {
                const float r1 = Hash01(i * 13 + 41), r2 = Hash01(i * 13 + 42), r3 = Hash01(i * 13 + 43);
                Vector3 head{ (r1 * 2.0f - 1.0f) * half.x * 0.8f, (r2 * 2.0f - 1.0f) * half.y * 0.8f, (r3 * 2.0f - 1.0f) * half.z * 0.8f };
                const int advance = static_cast<int>(std::fmod(t * speedScale * 2.0f + r3 * 24.0f, 24.0f));
                for (int k = 0; k < advance; ++k) head = head + SafeNormalize(TurbulenceFlow(head, s.frequency, t * 0.3f), Vector3{ 1.0f, 0.0f, 0.0f }) * step;
                Vector3 p = head;
                for (int j = 0; j < kPoints; ++j) {
                    points[j] = toWorld(p);
                    in[j] = inside(p);
                    p = p - SafeNormalize(TurbulenceFlow(p, s.frequency, t * 0.3f), Vector3{ 1.0f, 0.0f, 0.0f }) * step;
                }
                DrawStreak(lines, points, in);
            }
        }
    }

    void ParticleSystem::DrawEmitterDebug(const EmitterState& e) {
        LineRenderer* lines = LineRenderer::GetInstance();
        const ParticleEmitterSettings& s = e.settings;
        const float thickness = e.objectId == Options().selected ? 2.0f : 1.2f;
        const Vector3 half = s.shapeSize * 0.5f;
        if (s.shape == "Box") {
            lines->AddBox(e.world, Vector3{ 0.0f, 0.0f, 0.0f }, s.shapeSize, kEmitterColor, thickness);
        } else if (s.shape == "Sphere") {
            const float radius = Vector3::Length(Matrix4x4::TransformNormal(Vector3{ half.x, 0.0f, 0.0f }, e.world));
            lines->AddSphere(e.origin, radius, kEmitterColor, thickness, 24);
        } else if (s.shape == "Circle") {
            const Vector3 ax = Matrix4x4::TransformNormal(Vector3{ 1.0f, 0.0f, 0.0f }, e.world);
            const Vector3 az = Matrix4x4::TransformNormal(Vector3{ 0.0f, 0.0f, 1.0f }, e.world);
            lines->AddCircle(e.origin, SafeNormalize(ax, Vector3{ 1.0f, 0.0f, 0.0f }), SafeNormalize(az, Vector3{ 0.0f, 0.0f, 1.0f }),
                half.x * Vector3::Length(ax), kEmitterColor, thickness, 32);
        } else {
            const float c = 0.15f;
            lines->AddLine(e.origin - Vector3{ c, 0.0f, 0.0f }, e.origin + Vector3{ c, 0.0f, 0.0f }, kEmitterColor, thickness);
            lines->AddLine(e.origin - Vector3{ 0.0f, c, 0.0f }, e.origin + Vector3{ 0.0f, c, 0.0f }, kEmitterColor, thickness);
            lines->AddLine(e.origin - Vector3{ 0.0f, 0.0f, c }, e.origin + Vector3{ 0.0f, 0.0f, c }, kEmitterColor, thickness);
        }
        // 飛ぶ向き (矢印)
        const Vector3 dir = SafeNormalize(Matrix4x4::TransformNormal(SafeNormalize(s.direction, Vector3{ 0.0f, 1.0f, 0.0f }), e.world),
            Vector3{ 0.0f, 1.0f, 0.0f });
        Vector3 u, w;
        Basis(dir, u, w);
        const Vector3 tip = e.origin + dir * 0.8f;
        lines->AddLine(e.origin, tip, kEmitterColor, thickness);
        lines->AddLine(tip, tip - dir * 0.18f + u * 0.1f, kEmitterColor, thickness);
        lines->AddLine(tip, tip - dir * 0.18f - u * 0.1f, kEmitterColor, thickness);
    }

} // namespace EGGEngine
