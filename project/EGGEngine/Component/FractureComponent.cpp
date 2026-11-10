#include "EGGEngine/Component/FractureComponent.h"
#include <algorithm>
#include <cmath>

namespace EGGEngine {

    namespace {
        Vector3 ReadV3(const nlohmann::json& j, const char* key, const Vector3& fallback) {
            const auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
            for (const auto& v : *it) if (!v.is_number()) return fallback;
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        }
        float Len(const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
        Vector3 Norm(const Vector3& v, const Vector3& fallback) {
            const float l = Len(v);
            return l > 1e-6f ? Vector3{ v.x / l, v.y / l, v.z / l } : fallback;
        }
        // 行の長さ = 拡大率 (行ベクトル。行 0〜2 がローカルの X / Y / Z 軸)
        Vector3 RowScale(const Matrix4x4& m) {
            auto row = [&](int r) { return std::sqrt(m.m[r][0] * m.m[r][0] + m.m[r][1] * m.m[r][1] + m.m[r][2] * m.m[r][2]); };
            return Vector3{ row(0), row(1), row(2) };
        }
        Quaternion RotationOf(const Matrix4x4& m) {
            const Vector3 s = RowScale(m);
            Matrix4x4 r = Matrix4x4::MakeIdentity();
            for (int i = 0; i < 3; ++i) {
                const float k = (i == 0 ? s.x : i == 1 ? s.y : s.z);
                const float inv = k > 1e-8f ? 1.0f / k : 0.0f;
                for (int j = 0; j < 3; ++j) r.m[i][j] = m.m[i][j] * inv;
            }
            return Quaternion::Normalize(Quaternion::MakeFromRotationMatrix(r));
        }
    }

    // ============================================================
    //  設定
    // ============================================================
    void FractureComponent::Reflect(PropertyVisitor& v) {
        const bool ui = v.ShowsUI();
        v.Bool("enabled", enabled_);
        v.Json("planes", planes_);
        if (ui) v.Label("分割面 : 下の一覧で足す・動かす (Game View の丸をクリックするとギズモで動かせる)");
        v.Float("previewSpread", previewSpread_, 0.01f);
        if (ui) v.Label("previewSpread : 編集中のシーンで破片を外へずらして見せる (0 = 見せない。Play 中は使わない)");
        v.Bool("cap", cap_);
        if (!ui || cap_) v.Color("capColor", capColor_);
        if (ui && cap_) v.Label("capColor : 切り口の色 (a = 0 なら元の面と同じ色)");
        v.Label("割るきっかけ");
        v.String("breakEvent", breakEvent_);
        v.Bool("eventFromAnyone", eventFromAnyone_);
        v.Bool("breakNow", breakNow_);
        if (ui) v.Label("breakEvent : このイベントで割る (Events::Raise(名前, このオブジェクト)。eventFromAnyone なら、だれが出しても) / breakNow : オンにすると割る / ExecuteAction(\"Fracture\") でも割れる");
        v.Label("割れた後");
        v.Choice("mode", mode_, { "Scatter", "Stay" });
        if (!ui || mode_ == "Scatter") {
            v.Float("explodeForce", explodeForce_, 0.05f);
            v.Float("upForce", upForce_, 0.05f);
            v.Float("randomness", randomness_, 0.01f);
            v.Float("spin", spin_, 1.0f);
            v.Float("gravity", gravity_, 0.1f);
            v.Float("bounce", bounce_, 0.01f);
        }
        v.Float("lifetime", lifetime_, 0.05f);
        v.Float("shrinkTime", shrinkTime_, 0.01f);
        v.Bool("destroyAfter", destroyAfter_);
        if (ui) v.Label("lifetime : 破片が残る秒数 (0 = ずっと) / destroyAfter : 破片が消えたら元のオブジェクトも消す");
        if (mode_ != "Stay") mode_ = "Scatter";
        randomness_ = (std::clamp)(randomness_, 0.0f, 1.0f);
        bounce_ = (std::clamp)(bounce_, 0.0f, 1.0f);
        previewSpread_ = (std::max)(previewSpread_, 0.0f);
        lifetime_ = (std::max)(lifetime_, 0.0f);
        shrinkTime_ = (std::max)(shrinkTime_, 0.0f);
        if (!planes_.is_array()) planes_ = nlohmann::json::array();
    }

    std::vector<Fracture::Plane> FractureComponent::ReadPlanes(const nlohmann::json& planes) {
        std::vector<Fracture::Plane> out;
        if (!planes.is_array()) return out;
        for (const auto& p : planes) {
            if (!p.is_object()) continue;
            Fracture::Plane plane;
            plane.point = ReadV3(p, "point", Vector3{ 0.0f, 0.0f, 0.0f });
            plane.normal = Norm(ReadV3(p, "normal", Vector3{ 0.0f, 1.0f, 0.0f }), Vector3{ 0.0f, 1.0f, 0.0f });
            out.push_back(plane);
        }
        return out;
    }

    nlohmann::json FractureComponent::WritePlanes(const std::vector<Fracture::Plane>& planes) {
        nlohmann::json out = nlohmann::json::array();
        for (const auto& p : planes) {
            out.push_back({ { "point", { p.point.x, p.point.y, p.point.z } }, { "normal", { p.normal.x, p.normal.y, p.normal.z } } });
        }
        return out;
    }

    Fracture::Settings FractureComponent::ReadSettings(const nlohmann::json& params) {
        Fracture::Settings s;
        const auto it = params.find("planes");
        if (it != params.end()) s.planes = ReadPlanes(*it);
        s.cap = params.value("cap", true);
        const auto c = params.find("capColor");
        if (c != params.end() && c->is_array() && c->size() == 4) {
            s.capColor = Vector4{ (*c)[0].get<float>(), (*c)[1].get<float>(), (*c)[2].get<float>(), (*c)[3].get<float>() };
        }
        return s;
    }

    float FractureComponent::ReadPreviewSpread(const nlohmann::json& params) { return params.value("previewSpread", 0.0f); }
    bool FractureComponent::ReadEnabled(const nlohmann::json& params) { return params.value("enabled", true); }

    // ============================================================
    //  実行
    // ============================================================
    void FractureComponent::Start() {
        broken_ = false;
        finished_ = false;
        age_ = 0.0f;
        shards_.clear();
    }

    void FractureComponent::OnEvent(const std::string& name, GameObject sender) {
        if (breakEvent_.empty() || name != breakEvent_) return;
        if (!eventFromAnyone_ && sender.IsValid() && sender.GetId() != owner.GetId()) return;
        Break();
    }

    void FractureComponent::Execute(float value, float /*dt*/) {
        if (value > 0.5f) Break();
    }

    bool FractureComponent::Break() {
        if (broken_ || !enabled_ || !events || !owner.IsValid()) return false;
        const std::string& modelPath = owner.GetModelPath();
        if (modelPath.empty() || Fracture::IsFracturePath(modelPath)) return false;

        Fracture::Settings settings;
        settings.planes = ReadPlanes(planes_);
        settings.cap = cap_;
        settings.capColor = capColor_;
        if (settings.planes.empty()) {
            // 面が無い : 中心付近を通る 3 枚をその場で決める
            settings.planes = Fracture::RandomPlanes(3, Vector3{ 0.0f, 0.0f, 0.0f }, 0.1f, static_cast<unsigned int>(rng_()));
        }

        // 破片を作る (モデルの切り分けは SceneObjectManager が行い、覚えておく)
        std::vector<Vector3> centers, halfSizes;
        const int count = events->PrepareFracture(Fracture::MakePiecePath(modelPath, settings, 0), centers, halfSizes);
        if (count <= 0) return false;

        const Matrix4x4 world = owner.GetWorldMatrix();
        const Quaternion rotation = RotationOf(world);
        const Vector3 scale = RowScale(world);
        Vector3 boundsMin{}, boundsMax{};
        const bool hasBounds = events->GetTreeBounds(owner.GetId(), boundsMin, boundsMax);
        const Vector3 origin = hasBounds ? (boundsMin + boundsMax) * 0.5f : owner.GetWorldPosition();
        floorY_ = hasBounds ? boundsMin.y : origin.y;

        std::uniform_real_distribution<float> u01(0.0f, 1.0f);
        std::uniform_real_distribution<float> u11(-1.0f, 1.0f);
        shards_.clear();
        for (int i = 0; i < count && i < static_cast<int>(centers.size()) && i < static_cast<int>(halfSizes.size()); ++i) {
            const Vector3& center = centers[static_cast<size_t>(i)];
            const Vector3& half = halfSizes[static_cast<size_t>(i)];
            GameObject piece = events->CreateObject(owner.GetName() + "_Piece", Fracture::MakePiecePath(modelPath, settings, i));
            if (!piece.IsValid()) continue;
            const Vector3 position = Matrix4x4::Transform(center, world);
            piece.SetPosition(position);
            piece.SetRotationQuaternion(rotation);
            piece.SetScale(scale);
            piece.SetTag(owner.GetTag());

            Shard shard;
            shard.object = piece;
            shard.baseScale = scale;
            // 床に当てる半径 : 破片の外枠の、いちばん長い半分 (ワールド。回るので向きは気にしない)
            const float maxScale = (std::max)({ scale.x, scale.y, scale.z });
            shard.radius = (std::max)({ half.x, half.y, half.z }) * maxScale * 0.7f;
            if (mode_ == "Scatter") {
                Vector3 out = Norm(position - origin, Vector3{ u11(rng_), 0.5f, u11(rng_) });
                out = Norm(out + Vector3{ u11(rng_), u11(rng_), u11(rng_) } * randomness_, out);
                const float speed = explodeForce_ * (1.0f + (u01(rng_) - 0.5f) * randomness_);
                shard.velocity = out * speed + Vector3{ 0.0f, upForce_ * (1.0f + (u01(rng_) - 0.5f) * randomness_), 0.0f };
                shard.spinAxis = Norm(Vector3{ u11(rng_), u11(rng_), u11(rng_) }, Vector3{ 0.0f, 1.0f, 0.0f });
                shard.spinSpeed = spin_ * (0.5f + u01(rng_)) * 3.14159265f / 180.0f;
            }
            shards_.push_back(shard);
        }

        broken_ = true;
        breakNow_ = false;
        age_ = 0.0f;
        owner.SetActiveRecursive(false);        // 元の見た目 (と子) を消す。このコンポーネントは RunsWhenInactive で動き続ける
        Raise(owner.GetName() + ".Broken");
        return true;
    }

    void FractureComponent::Update(float dt) {
        if (!broken_) {
            if (breakNow_) Break();
            return;
        }
        if (finished_) return;
        age_ += dt;

        if (mode_ == "Scatter") {
            for (Shard& s : shards_) {
                if (!s.object.IsValid() || s.resting) continue;
                s.velocity.y -= gravity_ * dt;
                Vector3 p = s.object.GetPosition() + s.velocity * dt;
                // 床 (割れた時の足元の高さ) で跳ねる
                if (p.y - s.radius < floorY_) {
                    p.y = floorY_ + s.radius;
                    if (s.velocity.y < 0.0f) s.velocity.y = -s.velocity.y * bounce_;
                    s.velocity.x *= 0.7f;
                    s.velocity.z *= 0.7f;
                    s.spinSpeed *= 0.6f;
                    if (std::fabs(s.velocity.y) < 0.4f && Len(Vector3{ s.velocity.x, 0.0f, s.velocity.z }) < 0.2f) s.resting = true;
                }
                s.object.SetPosition(p);
                if (s.spinSpeed > 0.0f) {
                    const Quaternion delta = Quaternion::MakeRotateAxisAngleQuaternion(s.spinAxis, s.spinSpeed * dt);
                    s.object.SetRotationQuaternion(Quaternion::Multiply(s.object.GetRotationQuaternion(), delta));
                }
            }
        }

        if (lifetime_ <= 0.0f) return;
        // 最後の shrinkTime 秒で縮んで消える
        const float left = lifetime_ - age_;
        if (left < shrinkTime_) {
            const float k = shrinkTime_ > 0.0f ? (std::max)(left / shrinkTime_, 0.0f) : 0.0f;
            for (Shard& s : shards_) if (s.object.IsValid()) s.object.SetScale(s.baseScale * k);
        }
        if (left <= 0.0f) {
            for (Shard& s : shards_) if (s.object.IsValid()) Destroy(s.object);
            shards_.clear();
            finished_ = true;
            if (destroyAfter_) Destroy(owner);
        }
    }

} // namespace EGGEngine
