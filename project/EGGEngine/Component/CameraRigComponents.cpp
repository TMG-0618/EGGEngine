#include "EGGEngine/Component/CameraRigComponents.h"
#include "EGGEngine/Component/CameraComponents.h"
#include "EGGEngine/DebugLog/DebugLog.h"
#include "EGGEngine/LineRenderer/LineRenderer.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <format>

namespace EGGEngine {

    namespace {
        Vector3 Lerp3(const Vector3& a, const Vector3& b, float t) { return a + (b - a) * t; }
        float Length3(const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
        Vector3 Normalize3(const Vector3& v, const Vector3& fallback = Vector3{ 0.0f, 0.0f, 1.0f }) {
            const float l = Length3(v);
            return l > 1e-6f ? v / l : fallback;
        }
        // フレームレートに依存しない、遅れ delay 秒の追いかけ (0 = すぐ)
        float Follow(float delay, float dt) { return delay <= 0.0f ? 1.0f : 1.0f - std::exp(-dt / delay); }
        float Approach(float value, float goal, float maxDelta) {
            if (value < goal) return (std::min)(goal, value + maxDelta);
            return (std::max)(goal, value - maxDelta);
        }
        float SmoothStep(float t) { t = (std::clamp)(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
    }

    // ============================================================
    // 曲線・向き
    // ============================================================
    namespace CameraRigMath {

        Vector3 EvalRail(const std::vector<Vector3>& pins, float t) {
            const int n = static_cast<int>(pins.size());
            if (n == 0) return Vector3{ 0.0f, 0.0f, 0.0f };
            if (n == 1) return pins[0];
            t = (std::clamp)(t, 0.0f, static_cast<float>(n - 1));
            const int i = (std::min)(static_cast<int>(t), n - 2);
            const float u = t - static_cast<float>(i);
            const Vector3& p0 = pins[(std::max)(i - 1, 0)];
            const Vector3& p1 = pins[i];
            const Vector3& p2 = pins[i + 1];
            const Vector3& p3 = pins[(std::min)(i + 2, n - 1)];
            // Catmull-Rom (ピンを必ず通る)
            const float u2 = u * u, u3 = u2 * u;
            return (p1 * 2.0f + (p2 - p0) * u + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * u2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * u3) * 0.5f;
        }

        std::vector<Vector3> SampleRail(const std::vector<Vector3>& pins, int perSegment) {
            std::vector<Vector3> points;
            const int n = static_cast<int>(pins.size());
            if (n < 2) { points = pins; return points; }
            perSegment = (std::max)(perSegment, 1);
            const int total = (n - 1) * perSegment;
            points.reserve(static_cast<size_t>(total) + 1);
            for (int k = 0; k <= total; ++k) points.push_back(EvalRail(pins, static_cast<float>(k) / perSegment));
            return points;
        }

        float ClosestOnRail(const std::vector<Vector3>& pins, const Vector3& point, int perSegment) {
            const int n = static_cast<int>(pins.size());
            if (n < 2) return 0.0f;
            const int total = (n - 1) * perSegment;
            float bestT = 0.0f, best = FLT_MAX;
            Vector3 prev = EvalRail(pins, 0.0f);
            for (int k = 1; k <= total; ++k) {
                const float t1 = static_cast<float>(k) / perSegment;
                const Vector3 next = EvalRail(pins, t1);
                // 区間 (prev → next) の上で一番近い所
                const Vector3 d = next - prev;
                const float len2 = d.x * d.x + d.y * d.y + d.z * d.z;
                float s = 0.0f;
                if (len2 > 1e-8f) {
                    const Vector3 w = point - prev;
                    s = (std::clamp)((w.x * d.x + w.y * d.y + w.z * d.z) / len2, 0.0f, 1.0f);
                }
                const Vector3 c = prev + d * s;
                const float dist = Length3(point - c);
                if (dist < best) { best = dist; bestT = t1 - (1.0f - s) / perSegment; }
                prev = next;
            }
            return bestT;
        }

        std::vector<Vector3> ReadPins(const nlohmann::json& j) {
            std::vector<Vector3> pins;
            if (!j.is_array()) return pins;
            for (const auto& p : j) {
                if (p.is_array() && p.size() == 3) pins.push_back(Vector3{ p[0].get<float>(), p[1].get<float>(), p[2].get<float>() });
            }
            return pins;
        }

        nlohmann::json WritePins(const std::vector<Vector3>& pins) {
            nlohmann::json j = nlohmann::json::array();
            for (const Vector3& p : pins) j.push_back(nlohmann::json::array({ p.x, p.y, p.z }));
            return j;
        }

        Vector3 RotationFromForward(const Vector3& forward) {
            const float horizontal = std::sqrt(forward.x * forward.x + forward.z * forward.z);
            // 左手系・+Z が正面。ヨー = Y 軸回り、ピッチ = X 軸回り (下を向くと正) (FollowCamera と同じ)
            return Vector3{ -std::atan2(forward.y, horizontal) * kRadToDeg, std::atan2(forward.x, forward.z) * kRadToDeg, 0.0f };
        }

        Vector3 ForwardFromRotation(const Vector3& r) {
            const float pitch = r.x * kDegToRad, yaw = r.y * kDegToRad;
            return Vector3{ std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        }
    }

    // ============================================================
    // CameraArea
    // ============================================================
    const std::vector<CameraArea*>& CameraArea::All() {
        static std::vector<CameraArea*> areas;
        return areas;
    }

    CameraArea::~CameraArea() {
        auto& areas = const_cast<std::vector<CameraArea*>&>(All());
        areas.erase(std::remove(areas.begin(), areas.end(), this), areas.end());
    }

    void CameraArea::Start() {
        auto& areas = const_cast<std::vector<CameraArea*>&>(All());
        if (std::find(areas.begin(), areas.end(), this) == areas.end()) areas.push_back(this);
        railT_ = -1.0f;
        railPins_ = CameraRigMath::ReadPins(rail_);
    }

    void CameraArea::Reflect(PropertyVisitor& v) {
        // Inspector では、今の形・パターンで使う物だけを出す (保存・読み込みは全部)
        const bool ui = v.ShowsUI();
        v.Label("範囲 (エリアの中心が 0,0,0)");
        v.Choice("shape", shape_, { "Box", "Sphere", "Cylinder" });
        if (!ui || shape_ == "Box") v.Vec3("size", size_, 0.05f);
        if (!ui || shape_ == "Sphere" || shape_ == "Cylinder") v.Float("radius", radius_, 0.05f);
        if (!ui || shape_ == "Cylinder") v.Float("height", height_, 0.05f);
        v.Int("priority", priority_);
        v.Label("カメラ");
        v.Choice("pattern", pattern_, { "Follow", "Fixed", "LookAt", "Rail" });
        v.Float("blendTime", blendTime_, 0.01f);
        v.Float("fov", fov_, 0.1f);
        const std::string pattern = pattern_.empty() ? std::string("Follow") : pattern_;
        if (!ui || pattern == "Follow") {
            v.Vec3("followOffset", followOffset_, 0.05f);
            v.Float("distanceScale", distanceScale_, 0.01f);
        }
        if (!ui || pattern == "Fixed" || pattern == "LookAt") v.Vec3("cameraPosition", cameraPosition_, 0.05f);
        if (!ui || pattern == "Fixed") v.Vec3("cameraRotation", cameraRotation_, 0.5f);
        if (!ui || pattern == "Rail") {
            v.Json("rail", rail_);      // ピン (Inspector の下の「レール」と、Game View で動かす)
            v.Float("railSmoothing", railSmoothing_, 0.01f);
            v.Vec3("railLookOffset", railLookOffset_, 0.05f);
        }
        if (!ui) return;
        if (pattern == "Follow") v.Label("相手の位置 + followOffset × distanceScale から相手を見る (distanceScale を大きくすると引く)");
        if (pattern == "Fixed") v.Label("cameraPosition から cameraRotation の向きで動かない");
        if (pattern == "LookAt") v.Label("cameraPosition から動かずに、相手の方を向く");
        if (pattern == "Rail") v.Label("レールの上の、相手に一番近い所から相手を見る");
        v.Label("fov : 0 = カメラの値のまま");
    }

    Matrix4x4 CameraArea::AreaMatrix() const {
        return StripScale(owner.GetWorldMatrix());
    }

    bool CameraArea::Contains(const Vector3& worldPoint) const {
        const Vector3 p = Matrix4x4::Transform(worldPoint, Matrix4x4::Inverse(AreaMatrix()));
        if (shape_ == "Sphere") return Length3(p) <= radius_;
        if (shape_ == "Cylinder") return std::sqrt(p.x * p.x + p.z * p.z) <= radius_ && std::fabs(p.y) <= height_ * 0.5f;
        return std::fabs(p.x) <= size_.x * 0.5f && std::fabs(p.y) <= size_.y * 0.5f && std::fabs(p.z) <= size_.z * 0.5f;
    }

    CameraPose CameraArea::Evaluate(const Vector3& lookPoint, float dt, bool snap) {
        CameraPose pose;
        pose.fov = fov_;
        const Matrix4x4 m = AreaMatrix();
        const std::string pattern = pattern_.empty() ? std::string("Follow") : pattern_;
        if (pattern == "Fixed" || pattern == "LookAt") {
            pose.position = Matrix4x4::Transform(cameraPosition_, m);
            if (pattern == "Fixed") pose.forward = Normalize3(Matrix4x4::TransformNormal(CameraRigMath::ForwardFromRotation(cameraRotation_), m));
            else pose.forward = Normalize3(lookPoint - pose.position);
            return pose;
        }
        if (pattern == "Rail") railPins_ = CameraRigMath::ReadPins(rail_);     // Play 中に Inspector で動かしても効くように、毎回読む
        if (pattern == "Rail" && !railPins_.empty()) {
            std::vector<Vector3> world;
            world.reserve(railPins_.size());
            for (const Vector3& p : railPins_) world.push_back(Matrix4x4::Transform(p, m));
            const float goal = CameraRigMath::ClosestOnRail(world, lookPoint);
            if (snap || railT_ < 0.0f) railT_ = goal;
            else railT_ += (goal - railT_) * Follow(railSmoothing_, dt);
            pose.position = CameraRigMath::EvalRail(world, railT_);
            pose.forward = Normalize3(lookPoint + railLookOffset_ - pose.position);
            return pose;
        }
        // Follow (レールのピンが無いときも)
        pose.position = lookPoint + followOffset_ * distanceScale_;
        pose.forward = Normalize3(lookPoint - pose.position);
        return pose;
    }

    // ============================================================
    // スクリプトからの切り替え・隠れたときの値
    // ============================================================
    CameraRigControl& CameraRigControl::Get() {
        static CameraRigControl control;
        return control;
    }

    CameraOcclusionFrame& CameraOcclusionFrame::Get() {
        static CameraOcclusionFrame frame;
        return frame;
    }

    // ============================================================
    // CameraRig
    // ============================================================
    CameraRig::~CameraRig() {
        // Play で動いていた物だけが片付ける (Inspector が表示のために作る一時的な物は、Play 中の値を消さない)
        if (!started_) return;
        CameraOcclusionFrame& frame = CameraOcclusionFrame::Get();
        if (frame.cameraObject == owner.GetId()) {
            frame.active = false;
            frame.dissolve.clear();
        }
        CameraRigControl::Get().Reset();
    }

    void CameraRig::Start() {
        started_ = true;
        snap_ = true;
        source_ = nullptr;
        startPosition_ = owner.GetWorldPosition();
        startRotation_ = owner.GetRotation();
        dissolveAmounts_.clear();
        cutoutStrength_ = 0.0f;
        pushedIn_ = 0.0f;
    }

    void CameraRig::Reflect(PropertyVisitor& v) {
        const bool ui = v.ShowsUI();
        v.Label("追う相手");
        v.ObjectRef("target", targetId_);
        v.Vec3("lookAtOffset", lookAtOffset_, 0.05f);
        v.Label("エリアの外のカメラ");
        v.Choice("pattern", pattern_, { "Follow", "Fixed", "LookAt" });
        if (!ui || pattern_ == "Follow" || pattern_.empty()) {
            v.Vec3("followOffset", followOffset_, 0.05f);
            v.Float("distanceScale", distanceScale_, 0.01f);
        }
        v.Float("followDelay", followDelay_, 0.01f);
        v.Float("blendTime", blendTime_, 0.01f);
        v.Bool("useAreas", useAreas_);
        if (ui && (pattern_ == "Fixed" || pattern_ == "LookAt")) v.Label("Fixed / LookAt : Play を始めたときのカメラの位置 (Fixed は向きも) のまま");
        v.Label("相手が物に隠れたとき (組み合わせられます)");
        v.Bool("silhouette", silhouette_);
        if (!ui || silhouette_) v.Color("silhouetteColor", silhouetteColor_);
        v.Bool("cutout", cutout_);
        if (!ui || cutout_) v.Float("cutoutRadius", cutoutRadius_, 0.02f);
        v.Bool("dissolve", dissolve_);
        if (!ui || dissolve_) {
            v.Float("dissolveDistance", dissolveDistance_, 0.05f);
            v.Float("dissolveDotSize", dissolveDotSize_, 0.1f);
        }
        v.Bool("pushIn", pushIn_);
        v.String("occluderTag", occluderTag_);
        v.Bool("debugDraw", debugDraw_);
        if (ui) v.Label("silhouette : 隠れた所を色で見せる / cutout : 相手の周りだけ透かす / dissolve : 隠した物を規則正しい粒にする (近いほど粒が小さくなる) / pushIn : カメラが物に埋まったら相手側へ抜ける");
    }

    CameraPose CameraRig::DefaultPose(const std::string& pattern, const Vector3& lookPoint, const Vector3& followOffset, float distanceScale) const {
        const CameraRigControl& control = CameraRigControl::Get();
        CameraPose pose;
        if (pattern == "Fixed") {
            pose.position = control.hasFixedPose ? control.fixedPosition : startPosition_;
            pose.forward = CameraRigMath::ForwardFromRotation(control.hasFixedPose ? control.fixedRotation : startRotation_);
            return pose;
        }
        if (pattern == "LookAt") {
            pose.position = control.hasLookAtPosition ? control.lookAtPosition : (control.hasFixedPose ? control.fixedPosition : startPosition_);
            pose.forward = Normalize3(lookPoint - pose.position);
            return pose;
        }
        pose.position = lookPoint + followOffset * distanceScale;
        pose.forward = Normalize3(lookPoint - pose.position);
        return pose;
    }

    void CameraRig::LateUpdate(float dt) {
        CameraRigControl& control = CameraRigControl::Get();
        const uint32_t targetId = control.target != 0 ? control.target : targetId_;
        const GameObject target = owner.WithId(targetId);
        const bool hasTarget = targetId != 0 && target.IsValid();
        const Vector3 targetBase = hasTarget ? target.GetWorldPosition() : owner.GetWorldPosition();
        const Vector3 look = hasTarget ? targetBase + lookAtOffset_
            : owner.GetWorldPosition() + CameraRigMath::ForwardFromRotation(owner.GetRotation()) * 10.0f;

        // 見る所を、少し遅れて追いかける
        if (snap_) smoothedLook_ = look;
        else smoothedLook_ = Lerp3(smoothedLook_, look, Follow(followDelay_, dt));

        // ---- どのパターンにするか : スクリプト > エリア (優先度の大きい方) > CameraRig ----
        const bool areasOn = control.areasEnabled >= 0 ? control.areasEnabled != 0 : useAreas_;
        CameraArea* area = nullptr;
        const void* source = this;
        std::string pattern = pattern_.empty() ? std::string("Follow") : pattern_;
        if (!control.pattern.empty()) {
            pattern = control.pattern;
            source = &control;
        } else if (areasOn && hasTarget) {
            for (CameraArea* a : CameraArea::All()) {
                if (!a->owner.IsValid() || !a->owner.IsActiveInHierarchy() || !a->Contains(targetBase)) continue;
                if (!area || a->GetPriority() > area->GetPriority()) area = a;
            }
            if (area) {
                source = area;
                pattern = area->GetPattern();
            }
        }
        const bool switched = source != source_ || pattern != sourcePattern_ || control.version != controlVersion_;
        if (switched) {
            blendFrom_ = current_;
            blendElapsed_ = 0.0f;
            blendDuration_ = control.blendTime >= 0.0f ? control.blendTime : (area ? area->GetBlendTime() : blendTime_);
            source_ = source;
            sourcePattern_ = pattern;
            controlVersion_ = control.version;
        }

        // ---- 目指す姿勢 ----
        const Vector3 followOffset = control.hasFollowOffset ? control.followOffset : followOffset_;
        const float distanceScale = control.distanceScale > 0.0f ? control.distanceScale : distanceScale_;
        CameraPose desired = area ? area->Evaluate(smoothedLook_, dt, snap_ || switched)
            : DefaultPose(pattern, smoothedLook_, followOffset, distanceScale);
        CameraComponent* camera = FindComponent<CameraComponent>(owner);
        const float baseFov = camera ? camera->GetFovDegrees() : 26.0f;
        if (control.fov > 0.0f) desired.fov = control.fov;
        if (desired.fov <= 0.0f) desired.fov = baseFov;

        // ---- 切り替わったときは、前の姿勢から blendTime 秒かけて移る ----
        if (snap_) {
            current_ = desired;
        } else {
            blendElapsed_ += dt;
            const float k = blendDuration_ > 0.0f ? SmoothStep(blendElapsed_ / blendDuration_) : 1.0f;
            if (blendFrom_.fov <= 0.0f) blendFrom_.fov = desired.fov;
            current_.position = Lerp3(blendFrom_.position, desired.position, k);
            current_.forward = Normalize3(Lerp3(blendFrom_.forward, desired.forward, k), desired.forward);
            current_.fov = blendFrom_.fov + (desired.fov - blendFrom_.fov) * k;
        }

        // ---- 隠れたとき (カメラが物に埋まったら内側へ・透かす・粒子化・シルエット) ----
        Vector3 eye = current_.position;
        UpdateOcclusion(hasTarget ? look : Vector3{}, hasTarget ? targetId : 0u, eye, dt);

        owner.SetWorldPosition(eye);
        owner.SetRotation(CameraRigMath::RotationFromForward(current_.forward));
        if (camera) camera->SetFovOverride(current_.fov);
        snap_ = false;
    }

    void CameraRig::UpdateOcclusion(const Vector3& lookPoint, uint32_t targetId, Vector3& eye, float dt) {
        const CameraRigControl& control = CameraRigControl::Get();
        auto pick = [](int value, bool fallback) { return value >= 0 ? value != 0 : fallback; };
        const bool silhouette = pick(control.silhouette, silhouette_);
        const bool cutout = pick(control.cutout, cutout_);
        const bool dissolve = pick(control.dissolve, dissolve_);
        const bool pushIn = pick(control.pushIn, pushIn_);

        CameraOcclusionFrame& frame = CameraOcclusionFrame::Get();
        frame.active = true;
        frame.cameraObject = owner.GetId();
        frame.targetId = targetId;
        frame.target = lookPoint;
        frame.silhouette = silhouette && targetId != 0;
        frame.silhouetteColor = control.hasSilhouetteColor ? control.silhouetteColor : silhouetteColor_;
        frame.dissolveCell = dissolveDotSize_;
        frame.dissolve.clear();
        if (targetId == 0 || !events) {
            frame.cutoutStrength = 0.0f;
            return;
        }

        // ---- 相手のどこを見るか : 相手 (と子) のモデルの外枠の、真ん中・上・下 (見る所 lookPoint も足す) ----
        //   1 本の線 (見る所) だけで調べると、低い物 (箱など) に相手の体が隠れても、線は上を通って気づけない
        std::vector<Vector3> samples;
        Vector3 center = lookPoint;
        Vector3 boundsMin, boundsMax;
        if (events->GetTreeBounds(targetId, boundsMin, boundsMax)) {
            center = (boundsMin + boundsMax) * 0.5f;
            const float up = (boundsMax.y - boundsMin.y) * 0.35f;
            samples = { center, center + Vector3{ 0.0f, up, 0.0f }, center - Vector3{ 0.0f, up, 0.0f } };
        }
        samples.push_back(lookPoint);
        frame.target = center;      // 透かす線は、相手の体の真ん中へ

        // 線ごとの結果を、物ごとにまとめる (距離はカメラからの m)
        struct Hit { Matrix4x4 worldToBox; float enter; float exit; bool containsEye; };
        auto query = [&](const Vector3& from, std::map<uint32_t, Hit>& out) {
            out.clear();
            std::vector<OccluderInfo> infos;
            for (const Vector3& sample : samples) {
                infos.clear();
                events->QueryOccluders(from, sample, targetId, occluderTag_, infos);
                const float length = Length3(sample - from);
                for (const OccluderInfo& info : infos) {
                    const float enter = info.enter * length, exit = info.exit * length;
                    auto [it, inserted] = out.try_emplace(info.id, Hit{ info.worldToBox, enter, exit, info.containsEye });
                    if (!inserted) {
                        it->second.enter = (std::min)(it->second.enter, enter);
                        it->second.exit = (std::max)(it->second.exit, exit);
                        it->second.containsEye = it->second.containsEye || info.containsEye;
                    }
                }
            }
        };
        std::map<uint32_t, Hit> hits;
        if (cutout || dissolve || pushIn) query(eye, hits);
        const float length = Length3(lookPoint - eye);

        // ---- 内側へ入る : カメラが物の中にあったら、相手側の面の少し先まで進める (戻るときはなめらかに) ----
        float pushGoal = 0.0f;
        if (pushIn && length > 0.01f) {
            for (const auto& [id, h] : hits) {
                if (h.containsEye) pushGoal = (std::max)(pushGoal, (h.exit + 0.3f) / length);
            }
            pushGoal = (std::min)(pushGoal, 0.9f);
        }
        pushedIn_ = pushGoal > pushedIn_ ? pushGoal : pushedIn_ + (pushGoal - pushedIn_) * Follow(0.25f, dt);
        if (pushedIn_ > 0.0005f) {
            eye = Lerp3(eye, lookPoint, pushedIn_);
            if (cutout || dissolve) query(eye, hits);
            else hits.clear();
        }

        // ---- 調べた線と、隠している物の箱を描く (debugDraw) ----
        if (debugDraw_) {
            LineRenderer* lines = LineRenderer::GetInstance();
            for (const Vector3& sample : samples) {
                std::vector<OccluderInfo> infos;
                events->QueryOccluders(eye, sample, targetId, occluderTag_, infos);
                lines->AddLine(eye, sample, infos.empty() ? Vector4{ 0.3f, 1.0f, 0.4f, 1.0f } : Vector4{ 1.0f, 0.3f, 0.3f, 1.0f }, 2.0f);
            }
            for (const auto& [id, h] : hits) {
                lines->AddBox(Matrix4x4::Inverse(h.worldToBox), Vector3{ 0.0f, 0.0f, 0.0f }, Vector3{ 2.0f, 2.0f, 2.0f },
                    h.containsEye ? Vector4{ 1.0f, 0.3f, 1.0f, 1.0f } : Vector4{ 1.0f, 0.85f, 0.2f, 1.0f }, 2.0f);
            }
            DebugLog::Watch("CameraRig", std::format("隠している物 {} / 透かす {:.2f} / 内側へ {:.2f} / 粒子化 {}",
                hits.size(), cutoutStrength_, pushedIn_, dissolveAmounts_.size()));
        }

        // ---- 透かす : 何かに隠れている間だけ、なめらかに強くする ----
        cutoutStrength_ = Approach(cutoutStrength_, cutout && !hits.empty() ? 1.0f : 0.0f, dt * 5.0f);
        frame.cutoutRadius = cutoutRadius_;
        frame.cutoutStrength = cutoutStrength_;

        // ---- 粒子化 : 隠している物ほど、カメラに近いほど隙間を増やす ----
        std::map<uint32_t, Matrix4x4> boxes;
        for (const auto& [id, h] : hits) {
            if (!dissolve) break;
            const float distance = h.containsEye ? 0.0f : h.enter;
            const float closeness = dissolveDistance_ > 0.0f ? (std::clamp)(1.0f - distance / dissolveDistance_, 0.0f, 1.0f) : 1.0f;
            const float goal = 0.35f + 0.65f * closeness;
            float& amount = dissolveAmounts_[id];
            amount = Approach(amount, goal, dt * 3.0f);
            boxes[id] = h.worldToBox;
            lastBoxes_[id] = h.worldToBox;
        }
        for (auto it = dissolveAmounts_.begin(); it != dissolveAmounts_.end();) {
            if (!boxes.count(it->first)) it->second = Approach(it->second, 0.0f, dt * 3.0f);
            if (it->second <= 0.0f) {
                lastBoxes_.erase(it->first);
                it = dissolveAmounts_.erase(it);
            } else {
                ++it;
            }
        }
        // 多く消えている物から 8 つまで
        std::vector<std::pair<float, uint32_t>> order;
        for (const auto& [id, amount] : dissolveAmounts_) order.emplace_back(amount, id);
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& [amount, id] : order) {
            if (frame.dissolve.size() >= CameraOcclusionFrame::kMaxDissolve) break;
            auto box = lastBoxes_.find(id);
            if (box != lastBoxes_.end()) frame.dissolve.push_back(CameraOcclusionFrame::Box{ box->second, amount });
        }
    }

} // namespace EGGEngine
