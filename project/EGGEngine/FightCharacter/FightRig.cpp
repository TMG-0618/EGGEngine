#include "FightRig.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <externals/nlohmann/json.hpp>

namespace EGGEngine::Fight {

    namespace {
        using json = nlohmann::ordered_json;

        constexpr float kPi = 3.14159265358979f;
        constexpr float kDegToRad = kPi / 180.0f;

        const PartInfo kParts[kPartCount] = {
            //  id            label        parent      chained  dir    limb
            { "Torso",     "胴",         -1,        false,  1.0f, -1 },
            { "Head",      "頭",         Torso,     false,  1.0f, -1 },
            { "UpperArmL", "上腕 L",     Torso,     false, -1.0f, ArmL },
            { "ForearmL",  "前腕 L",     UpperArmL, true,  -1.0f, ArmL },
            { "FistL",     "拳 L",       ForearmL,  true,  -1.0f, ArmL },
            { "UpperArmR", "上腕 R",     Torso,     false, -1.0f, ArmR },
            { "ForearmR",  "前腕 R",     UpperArmR, true,  -1.0f, ArmR },
            { "FistR",     "拳 R",       ForearmR,  true,  -1.0f, ArmR },
            { "ThighL",    "もも L",     Torso,     false, -1.0f, LegL },
            { "ShinL",     "すね L",     ThighL,    true,  -1.0f, LegL },
            { "FootL",     "足 L",       ShinL,     false, -1.0f, LegL },
            { "ThighR",    "もも R",     Torso,     false, -1.0f, LegR },
            { "ShinR",     "すね R",     ThighR,    true,  -1.0f, LegR },
            { "FootR",     "足 R",       ShinR,     false, -1.0f, LegR },
        };
        const LimbInfo kLimbs[kLimbCount] = {
            { "ArmL", "左腕", UpperArmL, ForearmL, FistL },
            { "ArmR", "右腕", UpperArmR, ForearmR, FistR },
            { "LegL", "左脚", ThighL, ShinL, FootL },
            { "LegR", "右脚", ThighR, ShinR, FootR },
        };

        float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

        Vector3 SafeNormalize(const Vector3& v, const Vector3& fallback) {
            const float length = Vector3::Length(v);
            return length > 1.0e-6f ? v / length : fallback;
        }

        // 3 つの軸の行き先 (回した後の X / Y / Z 軸) から、クォータニオンを作る
        Quaternion FromBasis(const Vector3& ax, const Vector3& ay, const Vector3& az) {
            // 列が軸の回転行列 R (R * v) の成分
            const float m00 = ax.x, m01 = ay.x, m02 = az.x;
            const float m10 = ax.y, m11 = ay.y, m12 = az.y;
            const float m20 = ax.z, m21 = ay.z, m22 = az.z;
            Quaternion q;
            const float trace = m00 + m11 + m22;
            if (trace > 0.0f) {
                const float s = std::sqrt(trace + 1.0f) * 2.0f;
                q.w = 0.25f * s;
                q.x = (m21 - m12) / s;
                q.y = (m02 - m20) / s;
                q.z = (m10 - m01) / s;
            } else if (m00 > m11 && m00 > m22) {
                const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
                q.w = (m21 - m12) / s;
                q.x = 0.25f * s;
                q.y = (m01 + m10) / s;
                q.z = (m02 + m20) / s;
            } else if (m11 > m22) {
                const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
                q.w = (m02 - m20) / s;
                q.x = (m01 + m10) / s;
                q.y = 0.25f * s;
                q.z = (m12 + m21) / s;
            } else {
                const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
                q.w = (m10 - m01) / s;
                q.x = (m02 + m20) / s;
                q.y = (m12 + m21) / s;
                q.z = 0.25f * s;
            }
            return Quaternion::Normalize(q);
        }

        // エラーに出すファイル名 (UTF-8)
        std::string FileLabel(const std::filesystem::path& path) {
            const std::u8string name = path.filename().u8string();
            return std::string(reinterpret_cast<const char*>(name.c_str()), name.size());
        }

        Quaternion Euler(const Vector3& degrees) { return Quaternion::MakeFromEulerDegrees(degrees); }

        // 箱の断面の 4 つの角 (ローカル。y はその面の高さ)
        void SectionCorners(const RigPart& part, float y, std::array<Vector3, 4>& out) {
            const float x0 = part.forward - part.depth * 0.5f, x1 = part.forward + part.depth * 0.5f;
            const float z0 = -part.width * 0.5f, z1 = part.width * 0.5f;
            out[0] = Vector3(x0, y, z0);
            out[1] = Vector3(x1, y, z0);
            out[2] = Vector3(x1, y, z1);
            out[3] = Vector3(x0, y, z1);
        }

        // ひじ・ひざを向ける既定の向き (腕は胴の空間、脚はキャラの空間)
        Vector3 DefaultPole(int limb) {
            switch (limb) {
            case ArmL: return Vector3(-0.5f, -1.0f, 0.35f);
            case ArmR: return Vector3(-0.5f, -1.0f, -0.35f);
            case LegL: return Vector3(1.0f, 0.0f, 0.15f);
            default:   return Vector3(1.0f, 0.0f, -0.15f);
            }
        }

        // ---- JSON ----
        double R3(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }
        json Vec(const Vector3& v) { return json::array({ R3(v.x), R3(v.y), R3(v.z) }); }
        Vector3 ReadVec(const json& j, const char* key, const Vector3& fallback) {
            if (!j.contains(key)) return fallback;
            const json& a = j[key];
            if (!a.is_array() || a.size() < 3) return fallback;
            return Vector3(a[0].get<float>(), a[1].get<float>(), a[2].get<float>());
        }

        const char* EaseId(Ease e) {
            switch (e) { case Ease::Step: return "Step"; case Ease::Smooth: return "Smooth"; default: return "Linear"; }
        }
        Ease EaseFrom(const std::string& s) {
            if (s == "Step") return Ease::Step;
            if (s == "Smooth") return Ease::Smooth;
            return Ease::Linear;
        }
        int PartFromId(const std::string& id) {
            for (int i = 0; i < kPartCount; ++i) if (id == kParts[i].id) return i;
            return -1;
        }

        // キー (withFrame = false なら構え : フレームと補間を書かない)
        json KeyToJson(const PoseKey& k, bool withFrame) {
            json jk;
            if (withFrame) {
                jk["f"] = k.frame;
                jk["ease"] = EaseId(k.ease);
                if (k.useStance) jk["stance"] = true;      // 基本の構えにつながっている (値も書いておく)
            }
            jk["root"] = Vec(k.root);
            jk["torso"] = Vec(k.torso);
            jk["head"] = Vec(k.head);
            for (int l = 0; l < kLimbCount; ++l) {
                const LimbPose& lp = k.limbs[l];
                // [目標 x, y, z, swivel, 拳の回転 / 足の向き x, y, z]
                jk[GetLimbInfo(l).id] = json::array({ R3(lp.target.x), R3(lp.target.y), R3(lp.target.z), R3(lp.swivel),
                    R3(lp.end.x), R3(lp.end.y), R3(lp.end.z) });
            }
            return jk;
        }
        PoseKey KeyFromJson(const json& jk, const PoseKey& fallback) {
            PoseKey k = fallback;
            k.frame = jk.value("f", 0);
            k.ease = EaseFrom(jk.value("ease", std::string("Linear")));
            k.useStance = jk.value("stance", false);
            k.root = ReadVec(jk, "root", k.root);
            k.torso = ReadVec(jk, "torso", k.torso);
            k.head = ReadVec(jk, "head", k.head);
            for (int l = 0; l < kLimbCount; ++l) {
                const char* id = GetLimbInfo(l).id;
                if (!jk.contains(id) || !jk[id].is_array() || jk[id].size() < 7) continue;
                const json& v = jk[id];
                LimbPose& lp = k.limbs[l];
                lp.target = Vector3(v[0].get<float>(), v[1].get<float>(), v[2].get<float>());
                lp.swivel = v[3].get<float>();
                lp.end = Vector3(v[4].get<float>(), v[5].get<float>(), v[6].get<float>());
            }
            return k;
        }

        // 見やすい JSON : 数字だけの配列と、短い物だけのオブジェクトは 1 行に書く
        bool IsFlat(const json& j) {
            if (j.is_array()) {
                for (const json& e : j) if (e.is_structured()) return false;
                return true;
            }
            if (j.is_object()) {
                if (j.size() > 10) return false;
                for (auto it = j.begin(); it != j.end(); ++it) {
                    if (it->is_object()) return false;
                    if (it->is_array() && !IsFlat(*it)) return false;
                }
                return true;
            }
            return true;
        }
        void Write(const json& j, std::string& out, int indent) {
            const std::string pad(static_cast<size_t>(indent) * 2, ' ');
            const std::string padIn(static_cast<size_t>(indent + 1) * 2, ' ');
            if (!j.is_structured() || j.empty()) { out += j.dump(); return; }
            if (IsFlat(j)) {
                // 1 行 (", " と ": " で区切る)
                if (j.is_array()) {
                    out += "[";
                    bool first = true;
                    for (const json& e : j) { if (!first) out += ", "; first = false; Write(e, out, indent); }
                    out += "]";
                } else {
                    out += "{ ";
                    bool first = true;
                    for (auto it = j.begin(); it != j.end(); ++it) {
                        if (!first) out += ", ";
                        first = false;
                        out += json(it.key()).dump() + ": ";
                        Write(*it, out, indent);
                    }
                    out += " }";
                }
                return;
            }
            if (j.is_array()) {
                out += "[\n";
                for (size_t i = 0; i < j.size(); ++i) {
                    out += padIn;
                    Write(j[i], out, indent + 1);
                    out += (i + 1 < j.size()) ? ",\n" : "\n";
                }
                out += pad + "]";
            } else {
                out += "{\n";
                size_t i = 0;
                for (auto it = j.begin(); it != j.end(); ++it, ++i) {
                    out += padIn + json(it.key()).dump() + ": ";
                    Write(*it, out, indent + 1);
                    out += (i + 1 < j.size()) ? ",\n" : "\n";
                }
                out += pad + "}";
            }
        }
    }

    const PartInfo& GetPartInfo(int part) { return kParts[std::clamp(part, 0, kPartCount - 1)]; }
    const LimbInfo& GetLimbInfo(int limb) { return kLimbs[std::clamp(limb, 0, kLimbCount - 1)]; }

    const char* BoxKindId(BoxKind kind) {
        switch (kind) {
        case BoxKind::Attack: return "Attack";
        case BoxKind::Push: return "Push";
        case BoxKind::Throw: return "Throw";
        default: return "Hurt";
        }
    }
    const char* BoxKindLabel(BoxKind kind) {
        switch (kind) {
        case BoxKind::Attack: return "攻撃";
        case BoxKind::Push: return "押し合い";
        case BoxKind::Throw: return "投げ";
        default: return "やられ";
        }
    }
    const char* StanceId(Stance stance) {
        switch (stance) { case Stance::Crouch: return "Crouch"; case Stance::Air: return "Air"; default: return "Stand"; }
    }
    const char* StanceLabel(Stance stance) {
        switch (stance) { case Stance::Crouch: return "しゃがみ"; case Stance::Air: return "空中"; default: return "立ち"; }
    }

    // ================================================================
    // 人形の寸法 (身長 約 1.8)
    // ================================================================
    Rig Rig::Default() {
        Rig rig;
        auto set = [&](int part, const Vector3& joint, float length, float width, float depth, float forward = 0.0f) {
            rig.parts[part] = RigPart{ joint, length, width, depth, forward };
        };
        set(Torso, Vector3(0.0f, 0.95f, 0.0f), 0.60f, 0.36f, 0.20f);
        set(Head, Vector3(0.0f, 0.66f, 0.0f), 0.24f, 0.19f, 0.22f, 0.01f);
        set(UpperArmL, Vector3(0.0f, 0.55f, 0.23f), 0.30f, 0.11f, 0.11f);
        set(ForearmL, Vector3(), 0.27f, 0.09f, 0.09f);
        set(FistL, Vector3(), 0.10f, 0.10f, 0.11f);
        set(UpperArmR, Vector3(0.0f, 0.55f, -0.23f), 0.30f, 0.11f, 0.11f);
        set(ForearmR, Vector3(), 0.27f, 0.09f, 0.09f);
        set(FistR, Vector3(), 0.10f, 0.10f, 0.11f);
        set(ThighL, Vector3(0.0f, 0.0f, 0.10f), 0.45f, 0.15f, 0.16f);
        set(ShinL, Vector3(), 0.42f, 0.12f, 0.12f);
        set(FootL, Vector3(), 0.08f, 0.10f, 0.26f, 0.06f);
        set(ThighR, Vector3(0.0f, 0.0f, -0.10f), 0.45f, 0.15f, 0.16f);
        set(ShinR, Vector3(), 0.42f, 0.12f, 0.12f);
        set(FootR, Vector3(), 0.08f, 0.10f, 0.26f, 0.06f);
        return rig;
    }

    Vector3 Rig::JointOf(int part) const {
        const PartInfo& info = GetPartInfo(part);
        // 前腕・拳・すね・足は、親の箱の先 (親の長さの所) につく
        if (info.parent >= 0 && GetPartInfo(info.parent).limb >= 0) {
            const RigPart& parent = parts[info.parent];
            return Vector3(0.0f, GetPartInfo(info.parent).dir * parent.length, 0.0f);
        }
        return parts[part].joint;
    }

    float Rig::BallRadius(int part) const {
        const RigPart& p = parts[part];
        switch (part) {
        case Head: return parts[Head].width * 0.33f;                            // 首
        case UpperArmL: case UpperArmR: return std::max(p.width, p.depth) * 0.62f;  // 肩
        case ThighL: case ThighR: return std::max(p.width, p.depth) * 0.58f;        // 股関節
        case FootL: case FootR: {                                               // 足首
            const RigPart& shin = parts[part == FootL ? ShinL : ShinR];
            return std::max(shin.width, shin.depth) * 0.55f;
        }
        default: return 0.0f;
        }
    }

    // ================================================================
    // ポーズ
    // ================================================================
    PoseKey DefaultPose(const Rig& rig) {
        (void)rig;
        // 見せる構え : 体の正面を手前 (カメラ) に向け、顔と構えは相手 (+X) へ向ける。左が前の構え
        PoseKey key;
        key.root = Vector3(0.0f, -0.15f, 0.0f);                 // 腰を落とす
        key.torso = Vector3(0.0f, 50.0f, -4.0f);                // 胸を手前へ 50° 回し、少し相手の方へ傾ける
        key.head = Vector3(0.0f, -38.0f, 0.0f);                 // 顔は相手の方へ戻す
        key.limbs[ArmL] = LimbPose{ Vector3(0.42f, 1.42f, -0.12f), 0.0f, Vector3() };     // 前の拳 : 相手の方、あごの高さ
        key.limbs[ArmR] = LimbPose{ Vector3(0.22f, 1.34f, -0.24f), 55.0f, Vector3() };     // 後ろの拳 : あごの前 (ひじは下へたたむ)
        key.limbs[LegL] = LimbPose{ Vector3(0.36f, 0.08f, -0.02f), -20.0f, Vector3(0.0f, 25.0f, 0.0f) };   // 前の足 : 相手の方
        key.limbs[LegR] = LimbPose{ Vector3(-0.34f, 0.08f, 0.02f), 160.0f, Vector3(0.0f, 120.0f, 0.0f) }; // 後ろの足 : ひざを外、つま先を手前へ
        return key;
    }

    Pose ToPose(const PoseKey& key) {
        Pose pose;
        pose.root = key.root;
        pose.torso = Euler(key.torso);
        pose.head = Euler(key.head);
        for (int i = 0; i < kLimbCount; ++i) {
            pose.limbs[i].target = key.limbs[i].target;
            pose.limbs[i].swivel = key.limbs[i].swivel;
            pose.limbs[i].end = Euler(key.limbs[i].end);
        }
        return pose;
    }

    PoseKey ToKey(const Pose& pose, int frame, Ease ease) {
        PoseKey key;
        key.frame = frame;
        key.ease = ease;
        key.root = pose.root;
        key.torso = Quaternion::ToEulerDegrees(pose.torso);
        key.head = Quaternion::ToEulerDegrees(pose.head);
        for (int i = 0; i < kLimbCount; ++i) {
            key.limbs[i].target = pose.limbs[i].target;
            key.limbs[i].swivel = pose.limbs[i].swivel;
            key.limbs[i].end = Quaternion::ToEulerDegrees(pose.limbs[i].end);
        }
        return key;
    }

    namespace {
        Pose Blend(const Pose& a, const Pose& b, float t) {
            Pose p;
            p.root = Vector3::Lerp(a.root, b.root, t);
            p.torso = Quaternion::Slerp(a.torso, b.torso, t);
            p.head = Quaternion::Slerp(a.head, b.head, t);
            for (int i = 0; i < kLimbCount; ++i) {
                p.limbs[i].target = Vector3::Lerp(a.limbs[i].target, b.limbs[i].target, t);
                p.limbs[i].swivel = a.limbs[i].swivel + (b.limbs[i].swivel - a.limbs[i].swivel) * t;
                p.limbs[i].end = Quaternion::Slerp(a.limbs[i].end, b.limbs[i].end, t);
            }
            return p;
        }
        float EaseT(Ease ease, float t) {
            switch (ease) {
            case Ease::Step: return 0.0f;
            case Ease::Smooth: return t * t * (3.0f - 2.0f * t);
            default: return t;
            }
        }
    }

    Pose EvaluatePose(const Action& action, const Rig& rig, float frame) {
        const std::vector<PoseKey>& keys = action.keys;
        if (keys.empty()) return ToPose(DefaultPose(rig));
        if (keys.size() == 1) return ToPose(keys.front());

        // 最後のキーより後 : ループなら最初のキーへ戻る間を補間する
        if (frame >= static_cast<float>(keys.back().frame)) {
            const PoseKey& last = keys.back();
            if (action.loop && action.frames > last.frame) {
                const float span = static_cast<float>(action.frames - last.frame + keys.front().frame);
                const float t = span > 0.0f ? (frame - static_cast<float>(last.frame)) / span : 0.0f;
                return Blend(ToPose(last), ToPose(keys.front()), EaseT(last.ease, Clamp(t, 0.0f, 1.0f)));
            }
            return ToPose(last);
        }
        if (frame <= static_cast<float>(keys.front().frame)) return ToPose(keys.front());

        for (size_t i = 0; i + 1 < keys.size(); ++i) {
            const PoseKey& a = keys[i];
            const PoseKey& b = keys[i + 1];
            if (frame >= static_cast<float>(a.frame) && frame < static_cast<float>(b.frame)) {
                const float span = static_cast<float>(b.frame - a.frame);
                const float t = span > 0.0f ? (frame - static_cast<float>(a.frame)) / span : 0.0f;
                return Blend(ToPose(a), ToPose(b), EaseT(a.ease, t));
            }
        }
        return ToPose(keys.back());
    }

    bool SolveTwoBone(const Vector3& root, const Vector3& target, float upperLength, float lowerLength,
        const Vector3& pole, Quaternion& upperRot, Quaternion& lowerRot, Vector3& elbow, bool flipHinge) {
        const float a = std::max(upperLength, 1.0e-4f);
        const float b = std::max(lowerLength, 1.0e-4f);
        const Vector3 toTarget = target - root;
        const float distance = Vector3::Length(toTarget);
        // 届く範囲に収める (伸ばしきり・たたみきりの少し手前)
        const float minReach = std::fabs(a - b) + 1.0e-3f;
        const float maxReach = a + b - 1.0e-4f;
        const float d = Clamp(distance, minReach, maxReach);
        const bool reached = distance <= a + b + 1.0e-3f && distance >= std::fabs(a - b) - 1.0e-3f;

        const Vector3 n = SafeNormalize(toTarget, Vector3(0.0f, -1.0f, 0.0f));
        // 曲げる向き : pole の、n に直角な成分
        Vector3 p = pole - n * Vector3::Dot(pole, n);
        if (Vector3::Length(p) < 1.0e-5f) p = Vector3::Perpendicular(n);
        p = SafeNormalize(p, Vector3(1.0f, 0.0f, 0.0f));

        // 余弦定理 : 肩 (根元) の角度
        const float cosA = Clamp((a * a + d * d - b * b) / (2.0f * a * d), -1.0f, 1.0f);
        const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
        elbow = root + n * (a * cosA) + p * (a * sinA);
        const Vector3 wrist = root + n * d;

        // ひじ・ひざの曲がる軸 (曲げる面に直角)。上の骨と下の骨で同じ軸にして、ひじを 1 軸で曲げる
        //   骨のローカルの Z 軸 (幅の向き) を曲がる軸にする → 立った姿勢で骨の向きが元の向き (X が前) にそろう
        //   ひざ (前へ曲がる) は n × p、ひじ (後ろへ曲がる) は p × n で +Z (キャラの左) 向きになる
        Vector3 hinge = SafeNormalize(Vector3::Cross(n, p), Vector3(0.0f, 0.0f, 1.0f));
        if (flipHinge) hinge = -hinge;
        const Vector3 upperDir = SafeNormalize(elbow - root, n);
        const Vector3 lowerDir = SafeNormalize(wrist - elbow, n);
        // 骨はローカルの -Y へ伸びる → 回した後の +Y 軸は、骨の向きの反対。X = Y × Z
        const Vector3 upY = -upperDir;
        const Vector3 loY = -lowerDir;
        upperRot = FromBasis(Vector3::Cross(upY, hinge), upY, hinge);
        lowerRot = FromBasis(Vector3::Cross(loY, hinge), loY, hinge);
        return reached;
    }

    void SolvePose(const Rig& rig, const Pose& pose, PoseResult& out) {
        // 胴 (足元の原点 + root のずれ + 腰の高さ)
        Transform& torso = out.parts[Torso];
        torso.position = pose.root + rig.parts[Torso].joint;
        torso.rotation = Quaternion::Normalize(pose.torso);
        // 頭
        Transform& head = out.parts[Head];
        head.position = torso.position + torso.rotation * rig.JointOf(Head);
        head.rotation = Quaternion::Normalize(torso.rotation * pose.head);

        for (int limb = 0; limb < kLimbCount; ++limb) {
            const LimbInfo& li = GetLimbInfo(limb);
            const bool isArm = limb == ArmL || limb == ArmR;
            const Vector3 rootPos = torso.position + torso.rotation * rig.JointOf(li.upper);
            const float upperLength = rig.parts[li.upper].length;
            const float lowerLength = rig.parts[li.lower].length;
            // 腕のひじの向きは胴と一緒に回す。脚のひざはキャラの前
            Vector3 pole = isArm ? torso.rotation * DefaultPole(limb) : DefaultPole(limb);
            const Vector3& target = pose.limbs[limb].target;
            const Vector3 n = SafeNormalize(target - rootPos, Vector3(0.0f, -1.0f, 0.0f));
            if (pose.limbs[limb].swivel != 0.0f) {
                pole = Quaternion::MakeRotateAxisAngleQuaternion(n, pose.limbs[limb].swivel * kDegToRad) * pole;
            }
            Quaternion upperRot, lowerRot;
            Vector3 elbow;
            out.reached[limb] = SolveTwoBone(rootPos, target, upperLength, lowerLength, pole, upperRot, lowerRot, elbow, isArm);

            out.parts[li.upper] = Transform{ rootPos, upperRot };
            out.parts[li.lower] = Transform{ elbow, lowerRot };
            const Vector3 endPos = elbow + lowerRot * rig.JointOf(li.end);
            // 拳は前腕について回る。足はキャラの空間の向き (ひざを曲げても、足の裏は地面に平らなまま)
            const Quaternion endRot = isArm ? lowerRot * pose.limbs[limb].end : pose.limbs[limb].end;
            out.parts[li.end] = Transform{ endPos, Quaternion::Normalize(endRot) };
        }
    }

    Vector3 PartCenter(const Rig& rig, const PoseResult& pose, int part) {
        const RigPart& p = rig.parts[part];
        const Transform& t = pose.parts[part];
        return t.position + t.rotation * Vector3(p.forward, GetPartInfo(part).dir * p.length * 0.5f, 0.0f);
    }

    void BuildBodyMesh(const Rig& rig, const PoseResult& pose, BodyMesh& out) {
        out.boxes.clear();
        out.balls.clear();

        // 子とつながっている部位 (B) : 先の面を、子の根元の面と同じにする
        std::array<int, kPartCount> chainedChild;
        chainedChild.fill(-1);
        for (int i = 0; i < kPartCount; ++i) {
            const PartInfo& info = GetPartInfo(i);
            if (info.chained && info.parent >= 0) chainedChild[info.parent] = i;
        }

        // 関節の面 (子の断面を、親と子の向きの中間に置く)
        auto jointFace = [&](int child, std::array<Vector3, 4>& face) {
            const int parent = GetPartInfo(child).parent;
            const Quaternion mid = Quaternion::Slerp(pose.parts[parent].rotation, pose.parts[child].rotation, 0.5f);
            std::array<Vector3, 4> local;
            SectionCorners(rig.parts[child], 0.0f, local);
            for (int k = 0; k < 4; ++k) face[k] = pose.parts[child].position + mid * local[k];
        };

        for (int i = 0; i < kPartCount; ++i) {
            const PartInfo& info = GetPartInfo(i);
            const RigPart& rp = rig.parts[i];
            const Transform& t = pose.parts[i];
            BodyMesh::Box box;
            box.part = i;

            std::array<Vector3, 4> base, tip;
            if (info.chained && info.parent >= 0) {
                jointFace(i, base);
                box.capBase = false;
            } else {
                std::array<Vector3, 4> local;
                SectionCorners(rp, 0.0f, local);
                for (int k = 0; k < 4; ++k) base[k] = t.position + t.rotation * local[k];
            }
            if (chainedChild[i] >= 0) {
                jointFace(chainedChild[i], tip);
                box.capTip = false;
            } else {
                std::array<Vector3, 4> local;
                SectionCorners(rp, info.dir * rp.length, local);
                for (int k = 0; k < 4; ++k) tip[k] = t.position + t.rotation * local[k];
            }
            Vector3 center;
            for (int k = 0; k < 4; ++k) {
                box.corners[k] = base[k];
                box.corners[k + 4] = tip[k];
                center += base[k];
                center += tip[k];
            }
            box.center = center / 8.0f;
            out.boxes.push_back(box);

            // A : 玉で埋める関節
            const float radius = rig.BallRadius(i);
            if (radius > 0.0f) out.balls.push_back(BodyMesh::Ball{ i, t.position, radius });
        }
    }

    Rect EvaluateBox(const HitBox& box, const Rig& rig, const PoseResult& pose, const Vector3& origin) {
        Rect r = EvaluateBox(box, rig, pose);
        if (box.bone < 0 || box.bone >= kPartCount) {
            r.x += origin.x;
            r.y += origin.y;
        }
        return r;
    }

    void OffsetPose(Pose& pose, const Vector3& offset) {
        pose.root = pose.root + offset;
        for (auto& limb : pose.limbs) limb.target = limb.target + offset;
    }

    Rect EvaluateBox(const HitBox& box, const Rig& rig, const PoseResult& pose) {
        Rect r{ box.x, box.y, box.w, box.h };
        if (box.bone >= 0 && box.bone < kPartCount) {
            const Vector3 c = PartCenter(rig, pose, box.bone);
            r.x += c.x;
            r.y += c.y;
        }
        return r;
    }

    FrameData ComputeFrameData(const Action& action) {
        FrameData fd;
        int first = -1, last = -1;
        for (const HitBox& b : action.boxes) {
            if (b.kind != BoxKind::Attack) continue;
            if (first < 0 || b.start < first) first = b.start;
            if (last < 0 || b.end > last) last = b.end;
        }
        if (first < 0) return fd;
        fd.startup = first + 1;                         // 攻撃判定が出る最初のフレーム (1 から数える)
        fd.active = last - first + 1;
        fd.recovery = std::max(0, action.frames - (last + 1));
        return fd;
    }

    int FindKey(const Action& action, int frame) {
        for (size_t i = 0; i < action.keys.size(); ++i) if (action.keys[i].frame == frame) return static_cast<int>(i);
        return -1;
    }

    void SortKeys(Action& action) {
        std::stable_sort(action.keys.begin(), action.keys.end(), [](const PoseKey& a, const PoseKey& b) { return a.frame < b.frame; });
    }

    // ================================================================
    // ファイル
    // ================================================================
    void CopyStance(const PoseKey& stance, PoseKey& key) {
        const int frame = key.frame;
        const Ease ease = key.ease;
        key = stance;
        key.frame = frame;
        key.ease = ease;
        key.useStance = true;
    }

    int ApplyStance(Character& character) {
        int count = 0;
        for (Action& a : character.actions) {
            for (PoseKey& k : a.keys) {
                if (!k.useStance) continue;
                CopyStance(character.stance, k);
                ++count;
            }
        }
        return count;
    }

    Action MakeDefaultAction(const Character& character, const std::string& name, int frames, bool loop) {
        Action action;
        action.name = name;
        action.command = "";
        action.frames = std::max(1, frames);
        action.loop = loop;
        PoseKey key;
        key.frame = 0;
        key.ease = Ease::Smooth;
        CopyStance(character.stance, key);
        action.keys.push_back(key);
        if (!loop && action.frames > 1) {               // ループしない技は、終わりも構えに戻る
            key.frame = action.frames - 1;
            action.keys.push_back(key);
        }
        // やられ判定 (頭・胴は部位について動く。脚はキャラの位置) と押し合い
        auto hurt = [&](int part, float w, float h) {
            HitBox b;
            b.kind = BoxKind::Hurt;
            b.bone = part;
            b.x = 0.0f;
            b.y = 0.0f;
            b.w = w;
            b.h = h;
            b.start = 0;
            b.end = action.frames - 1;
            action.boxes.push_back(b);
        };
        hurt(Head, 0.28f, 0.30f);
        hurt(Torso, 0.40f, 0.66f);
        HitBox legs;                                    // 脚 (キャラの位置について動く)
        legs.kind = BoxKind::Hurt;
        legs.x = 0.0f;
        legs.y = 0.45f;
        legs.w = 0.45f;
        legs.h = 0.90f;
        legs.start = 0;
        legs.end = action.frames - 1;
        action.boxes.push_back(legs);
        HitBox push;
        push.kind = BoxKind::Push;
        push.x = 0.0f;
        push.y = 0.85f;
        push.w = 0.40f;
        push.h = 1.7f;
        push.start = 0;
        push.end = action.frames - 1;
        action.boxes.push_back(push);
        return action;
    }

    Character MakeDefaultCharacter(const std::string& name) {
        Character c;
        c.name = name;
        c.rig = Rig::Default();
        c.stance = DefaultPose(c.rig);
        c.actions.push_back(MakeDefaultAction(c, "Idle", 60, true));
        return c;
    }

    std::string ToJson(const Character& character) {
        json root;
        root["version"] = 2;
        root["name"] = character.name;

        json rig = json::object();
        for (int i = 0; i < kPartCount; ++i) {
            const RigPart& p = character.rig.parts[i];
            json jp;
            const PartInfo& info = GetPartInfo(i);
            const bool jointFromParent = info.parent >= 0 && GetPartInfo(info.parent).limb >= 0;
            if (!jointFromParent) jp["joint"] = Vec(p.joint);
            jp["size"] = json::array({ R3(p.depth), R3(p.length), R3(p.width) });
            if (p.forward != 0.0f) jp["forward"] = R3(p.forward);
            rig[info.id] = jp;
        }
        root["rig"] = rig;
        root["stance"] = KeyToJson(character.stance, false);
        root["gravity"] = R3(character.gravity);
        if (!character.model.path.empty()) {
            json jm;
            jm["path"] = character.model.path;
            jm["yaw"] = R3(character.model.yaw);
            jm["scale"] = R3(character.model.scale);
            jm["ik"] = character.model.fitIK;
            json bones = json::object();
            for (int i = 0; i < kPartCount; ++i) {
                if (!character.model.bones[i].empty()) bones[GetPartInfo(i).id] = character.model.bones[i];
            }
            jm["bones"] = bones;
            root["model"] = jm;
        }
        root["input"] = json{ { "charge", character.input.chargeFrames }, { "motion", character.input.motionFrames },
            { "buffer", character.input.buttonBuffer } };

        json actions = json::array();
        for (const Action& a : character.actions) {
            json ja;
            ja["name"] = a.name;
            ja["command"] = a.command;
            ja["stance"] = StanceId(a.stance);
            ja["frames"] = a.frames;
            ja["loop"] = a.loop;
            ja["damage"] = a.damage;
            ja["hitstun"] = a.hitstun;
            ja["blockstun"] = a.blockstun;
            json keys = json::array();
            for (const PoseKey& k : a.keys) keys.push_back(KeyToJson(k, true));
            ja["keys"] = keys;
            json boxes = json::array();
            for (const HitBox& b : a.boxes) {
                json jb;
                jb["kind"] = BoxKindId(b.kind);
                jb["rect"] = json::array({ R3(b.x), R3(b.y), R3(b.w), R3(b.h) });
                jb["frames"] = json::array({ b.start, b.end });
                if (b.bone >= 0) jb["bone"] = GetPartInfo(b.bone).id;
                boxes.push_back(jb);
            }
            ja["boxes"] = boxes;
            // 動き : [フレーム, 前の速さ, 上の速さ, 保つ, 重力]
            json motion;
            if (a.inheritMotion) motion["inherit"] = true;
            json moves = json::array();
            for (const MoveKey& m : a.moves) moves.push_back(json::array({ m.frame, R3(m.vx), R3(m.vy), m.hold, m.gravity }));
            if (!moves.empty()) motion["moves"] = moves;
            if (!a.landAction.empty()) motion["land"] = a.landAction;
            if (!motion.empty()) ja["motion"] = motion;
            if (!a.invuln.empty()) {
                json inv = json::array();
                for (const Invuln& v : a.invuln) {
                    json types = json::array();
                    if (v.flags & kInvulnStrike) types.push_back("Strike");
                    if (v.flags & kInvulnThrow) types.push_back("Throw");
                    if (v.flags & kInvulnAir) types.push_back("Air");
                    inv.push_back(json{ { "frames", json::array({ v.start, v.end }) }, { "type", types } });
                }
                ja["invuln"] = inv;
            }
            actions.push_back(ja);
        }
        root["actions"] = actions;

        std::string text;
        Write(root, text, 0);
        text += "\n";
        return text;
    }

    bool FromJson(const std::string& text, Character& character, std::string& error) {
        json root = json::parse(text, nullptr, false);
        if (root.is_discarded() || !root.is_object()) {
            error = "JSON として読めません";
            return false;
        }
        if (root.value("version", 0) != 2) {
            error = "形式が違います (version 2 のキャラクターのファイルではありません)";
            return false;
        }
        try {
            Character c;
            c.name = root.value("name", std::string("Character"));
            c.rig = Rig::Default();
            if (root.contains("rig") && root["rig"].is_object()) {
                const json& rig = root["rig"];
                for (int i = 0; i < kPartCount; ++i) {
                    const char* id = GetPartInfo(i).id;
                    if (!rig.contains(id)) continue;
                    const json& jp = rig[id];
                    RigPart& p = c.rig.parts[i];
                    p.joint = ReadVec(jp, "joint", p.joint);
                    const Vector3 size = ReadVec(jp, "size", Vector3(p.depth, p.length, p.width));
                    p.depth = size.x;
                    p.length = size.y;
                    p.width = size.z;
                    p.forward = jp.value("forward", p.forward);
                }
            }
            // 基本の構え (前の版のファイルには無いので、エンジンの標準の構え)
            c.stance = DefaultPose(c.rig);
            if (root.contains("stance") && root["stance"].is_object()) c.stance = KeyFromJson(root["stance"], c.stance);
            c.stance.frame = 0;
            c.gravity = std::max(0.1f, root.value("gravity", c.gravity));
            if (root.contains("model") && root["model"].is_object()) {
                const json& jm = root["model"];
                c.model.path = jm.value("path", std::string());
                c.model.yaw = jm.value("yaw", 0.0f);
                c.model.scale = std::max(0.001f, jm.value("scale", 1.0f));
                c.model.fitIK = jm.value("ik", true);
                if (jm.contains("bones") && jm["bones"].is_object()) {
                    for (int i = 0; i < kPartCount; ++i) c.model.bones[i] = jm["bones"].value(GetPartInfo(i).id, std::string());
                }
            }
            if (root.contains("input") && root["input"].is_object()) {
                const json& in = root["input"];
                c.input.chargeFrames = std::max(1, in.value("charge", c.input.chargeFrames));
                c.input.motionFrames = std::max(1, in.value("motion", c.input.motionFrames));
                c.input.buttonBuffer = std::max(0, in.value("buffer", c.input.buttonBuffer));
            }
            c.stance.useStance = false;
            if (root.contains("actions") && root["actions"].is_array()) {
                for (const json& ja : root["actions"]) {
                    Action a;
                    a.name = ja.value("name", std::string("Action"));
                    a.command = ja.value("command", std::string());
                    const std::string stance = ja.value("stance", std::string("Stand"));
                    a.stance = stance == "Crouch" ? Stance::Crouch : (stance == "Air" ? Stance::Air : Stance::Stand);
                    a.frames = std::max(1, ja.value("frames", 30));
                    a.loop = ja.value("loop", false);
                    a.damage = ja.value("damage", 0);
                    a.hitstun = ja.value("hitstun", 0);
                    a.blockstun = ja.value("blockstun", 0);
                    if (ja.contains("keys") && ja["keys"].is_array()) {
                        for (const json& jk : ja["keys"]) a.keys.push_back(KeyFromJson(jk, c.stance));
                        SortKeys(a);
                    }
                    if (ja.contains("boxes") && ja["boxes"].is_array()) {
                        for (const json& jb : ja["boxes"]) {
                            HitBox b;
                            const std::string kind = jb.value("kind", std::string("Hurt"));
                            for (int k = 0; k < static_cast<int>(BoxKind::kCount); ++k) {
                                if (kind == BoxKindId(static_cast<BoxKind>(k))) b.kind = static_cast<BoxKind>(k);
                            }
                            if (jb.contains("rect") && jb["rect"].is_array() && jb["rect"].size() >= 4) {
                                const json& r = jb["rect"];
                                b.x = r[0].get<float>();
                                b.y = r[1].get<float>();
                                b.w = r[2].get<float>();
                                b.h = r[3].get<float>();
                            }
                            if (jb.contains("frames") && jb["frames"].is_array() && jb["frames"].size() >= 2) {
                                b.start = jb["frames"][0].get<int>();
                                b.end = jb["frames"][1].get<int>();
                            }
                            b.bone = PartFromId(jb.value("bone", std::string()));
                            a.boxes.push_back(b);
                        }
                    }
                    if (ja.contains("motion") && ja["motion"].is_object()) {
                        const json& m = ja["motion"];
                        a.inheritMotion = m.value("inherit", false);
                        a.landAction = m.value("land", std::string());
                        if (m.contains("moves") && m["moves"].is_array()) {
                            for (const json& k : m["moves"]) {
                                if (!k.is_array() || k.size() < 5) continue;
                                a.moves.push_back(MoveKey{ k[0].get<int>(), k[1].get<float>(), k[2].get<float>(), k[3].get<bool>(), k[4].get<bool>() });
                            }
                            std::stable_sort(a.moves.begin(), a.moves.end(), [](const MoveKey& x, const MoveKey& y) { return x.frame < y.frame; });
                        }
                    }
                    if (ja.contains("invuln") && ja["invuln"].is_array()) {
                        for (const json& v : ja["invuln"]) {
                            Invuln inv;
                            inv.flags = 0;
                            if (v.contains("frames") && v["frames"].is_array() && v["frames"].size() >= 2) {
                                inv.start = v["frames"][0].get<int>();
                                inv.end = v["frames"][1].get<int>();
                            }
                            if (v.contains("type") && v["type"].is_array()) {
                                for (const json& t : v["type"]) {
                                    const std::string type = t.get<std::string>();
                                    if (type == "Strike") inv.flags |= kInvulnStrike;
                                    if (type == "Throw") inv.flags |= kInvulnThrow;
                                    if (type == "Air") inv.flags |= kInvulnAir;
                                }
                            }
                            a.invuln.push_back(inv);
                        }
                    }
                    c.actions.push_back(std::move(a));
                }
            }
            ApplyStance(c);         // つながったキーは構えの値にそろえる
            character = std::move(c);
            return true;
        } catch (const std::exception& e) {
            error = std::string("読み込めませんでした : ") + e.what();
            return false;
        }
    }

    bool SaveFile(const std::filesystem::path& path, const Character& character, std::string& error) {
        std::ofstream file(path, std::ios::binary);
        if (!file) {
            error = "ファイルを開けません : " + FileLabel(path);
            return false;
        }
        file << ToJson(character);
        if (!file) {
            error = "書き込めませんでした : " + FileLabel(path);
            return false;
        }
        return true;
    }

    bool LoadFile(const std::filesystem::path& path, Character& character, std::string& error) {
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            error = "ファイルを開けません : " + FileLabel(path);
            return false;
        }
        std::stringstream ss;
        ss << file.rdbuf();
        return FromJson(ss.str(), character, error);
    }

} // namespace EGGEngine::Fight
