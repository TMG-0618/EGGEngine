#include "FightRetarget.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace EGGEngine::Fight {

    namespace {
        constexpr float kDegToRad = 3.14159265358979f / 180.0f;

        Vector3 SafeNormalize(const Vector3& v, const Vector3& fallback) {
            const float length = Vector3::Length(v);
            return length > 1.0e-6f ? v / length : fallback;
        }

        // 軸の行き先 (回した後の X / Y / Z) から回転を作る
        Quaternion FromBasis(const Vector3& ax, const Vector3& ay, const Vector3& az) {
            const float m00 = ax.x, m01 = ay.x, m02 = az.x;
            const float m10 = ax.y, m11 = ay.y, m12 = az.y;
            const float m20 = ax.z, m21 = ay.z, m22 = az.z;
            Quaternion q;
            const float trace = m00 + m11 + m22;
            if (trace > 0.0f) {
                const float s = std::sqrt(trace + 1.0f) * 2.0f;
                q.w = 0.25f * s; q.x = (m21 - m12) / s; q.y = (m02 - m20) / s; q.z = (m10 - m01) / s;
            } else if (m00 > m11 && m00 > m22) {
                const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
                q.w = (m21 - m12) / s; q.x = 0.25f * s; q.y = (m01 + m10) / s; q.z = (m02 + m20) / s;
            } else if (m11 > m22) {
                const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
                q.w = (m02 - m20) / s; q.x = (m01 + m10) / s; q.y = 0.25f * s; q.z = (m12 + m21) / s;
            } else {
                const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
                q.w = (m10 - m01) / s; q.x = (m02 + m20) / s; q.y = (m12 + m21) / s; q.z = 0.25f * s;
            }
            return Quaternion::Normalize(q);
        }

        // u の向きを v の向きへ回す一番小さい回転
        Quaternion FromTo(const Vector3& u, const Vector3& v) {
            const Vector3 a = SafeNormalize(u, Vector3(0.0f, 1.0f, 0.0f));
            const Vector3 b = SafeNormalize(v, Vector3(0.0f, 1.0f, 0.0f));
            const float d = Vector3::Dot(a, b);
            if (d < -0.9999f) {
                // 反対向き : 直角な軸で 180°
                Vector3 axis = Vector3::Cross(Vector3(1.0f, 0.0f, 0.0f), a);
                if (Vector3::Length(axis) < 1.0e-3f) axis = Vector3::Cross(Vector3(0.0f, 1.0f, 0.0f), a);
                return Quaternion::MakeRotateAxisAngleQuaternion(SafeNormalize(axis, Vector3(0.0f, 0.0f, 1.0f)), 3.14159265f);
            }
            const Vector3 c = Vector3::Cross(a, b);
            Quaternion q;
            q.x = c.x; q.y = c.y; q.z = c.z; q.w = 1.0f + d;
            return Quaternion::Normalize(q);
        }

        // primary (部位のローカルの軸) を d に、secondary を s (d に直角にする) に合わせる回転
        Quaternion AlignAxes(const Vector3& primary, const Vector3& secondary, const Vector3& d, const Vector3& s) {
            const Vector3 dn = SafeNormalize(d, primary);
            Vector3 sn = s - dn * Vector3::Dot(s, dn);
            if (Vector3::Length(sn) < 1.0e-3f) {
                // 向きがそろって決まらない : ほかの軸を使う
                const Vector3 alt = std::fabs(dn.z) < 0.9f ? Vector3(0.0f, 0.0f, 1.0f) : Vector3(1.0f, 0.0f, 0.0f);
                sn = alt - dn * Vector3::Dot(alt, dn);
            }
            sn = SafeNormalize(sn, Vector3(1.0f, 0.0f, 0.0f));
            const Quaternion local = FromBasis(primary, secondary, Vector3::Cross(primary, secondary));
            const Quaternion world = FromBasis(dn, sn, Vector3::Cross(dn, sn));
            return Quaternion::Normalize(world * Quaternion::Inverse(local));
        }

        // 部位の伸びる軸とねじれの基準 (部位のローカル)
        Vector3 PartAxis(int part) {
            if (part == Torso || part == Head) return Vector3(0.0f, 1.0f, 0.0f);
            if (part == FootL || part == FootR) return Vector3(1.0f, 0.0f, 0.0f);
            return Vector3(0.0f, -1.0f, 0.0f);
        }
        Vector3 PartTwist(int part) {
            if (part == FootL || part == FootR) return Vector3(0.0f, 1.0f, 0.0f);
            return Vector3(1.0f, 0.0f, 0.0f);
        }

        // ---- 名前の読み取り ----
        std::string Lower(const std::string& s) {
            std::string out;
            for (char c : s) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return out;
        }
        bool StartsWith(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }
        bool EndsWith(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }

        // 名前を「左右」と「中身」に分ける (例 : mixamorig:LeftForeArm → L / forearm、upper_arm.L → L / upper_arm)
        void SplitName(const std::string& name, char& side, std::string& core) {
            std::string n = Lower(name);
            const size_t colon = n.rfind(':');
            if (colon != std::string::npos) n = n.substr(colon + 1);
            for (const char* prefix : { "def-", "def_", "org-", "mch-", "j_bip_", "bip01_", "bip01 ", "bip001_", "bip001 ", "b_", "bone_" }) {
                if (StartsWith(n, prefix)) n = n.substr(std::string(prefix).size());
            }
            side = 0;
            auto take = [&](const std::string& marker, char s, bool front) {
                if (side != 0) return;
                if (front ? StartsWith(n, marker) : EndsWith(n, marker)) {
                    side = s;
                    n = front ? n.substr(marker.size()) : n.substr(0, n.size() - marker.size());
                }
            };
            take("left", 'L', true); take("right", 'R', true);
            take("left", 'L', false); take("right", 'R', false);
            for (const char* m : { ".l", "_l", "-l", " l" }) take(m, 'L', false);
            for (const char* m : { ".r", "_r", "-r", " r" }) take(m, 'R', false);
            for (const char* m : { "l_", "l.", "l " }) take(m, 'L', true);
            for (const char* m : { "r_", "r.", "r " }) take(m, 'R', true);
            if (side == 0) {
                const size_t l = n.find("left"), r = n.find("right");
                if (l != std::string::npos) { side = 'L'; n.erase(l, 4); }
                else if (r != std::string::npos) { side = 'R'; n.erase(r, 5); }
            }
            core.clear();
            for (char c : n) if (std::isalnum(static_cast<unsigned char>(c))) core += c;    // 記号を外す (upper_arm → upperarm)
        }
    }

    // ================================================================
    // 名前から当てはめる
    // ================================================================
    std::array<std::string, kPartCount> GuessBones(const SkinnedModelData& skin) {
        std::array<std::string, kPartCount> result;
        struct Rule { int part; char side; std::vector<const char*> names; };
        const std::vector<Rule> rules = {
            { Torso, 0, { "hips", "pelvis", "hip", "root" } },
            { Head, 0, { "head" } },
            { UpperArmL, 'L', { "upperarm", "arm", "uparm" } }, { UpperArmR, 'R', { "upperarm", "arm", "uparm" } },
            { ForearmL, 'L', { "forearm", "lowerarm", "elbow", "lowarm" } }, { ForearmR, 'R', { "forearm", "lowerarm", "elbow", "lowarm" } },
            { FistL, 'L', { "hand", "wrist" } }, { FistR, 'R', { "hand", "wrist" } },
            { ThighL, 'L', { "upleg", "upperleg", "thigh", "upleg" } }, { ThighR, 'R', { "upleg", "upperleg", "thigh" } },
            { ShinL, 'L', { "leg", "lowerleg", "shin", "calf", "knee", "lowleg" } }, { ShinR, 'R', { "leg", "lowerleg", "shin", "calf", "knee", "lowleg" } },
            { FootL, 'L', { "foot", "ankle" } }, { FootR, 'R', { "foot", "ankle" } },
        };
        std::vector<char> sides(skin.bones.size());
        std::vector<std::string> cores(skin.bones.size());
        for (size_t i = 0; i < skin.bones.size(); ++i) SplitName(skin.bones[i].name, sides[i], cores[i]);

        for (const Rule& rule : rules) {
            // 名前の候補の順に、中身がぴったり同じボーンを探す (数字の付いた物 spine1 などは後回し)
            int best = -1;
            for (size_t k = 0; k < rule.names.size() && best < 0; ++k) {
                for (size_t i = 0; i < skin.bones.size(); ++i) {
                    if (sides[i] != rule.side) continue;
                    if (cores[i] == rule.names[k]) { best = static_cast<int>(i); break; }
                }
            }
            if (best >= 0) result[rule.part] = skin.bones[best].name;
        }
        // 腰が見つからない (Blender の metarig は spine が腰) : 左ももの親
        if (result[Torso].empty() && !result[ThighL].empty()) {
            for (size_t i = 0; i < skin.bones.size(); ++i) {
                if (skin.bones[i].name == result[ThighL] && skin.bones[i].parent >= 0) {
                    result[Torso] = skin.bones[skin.bones[i].parent].name;
                    break;
                }
            }
        }
        return result;
    }

    // ================================================================
    // 合わせた向き
    // ================================================================
    Vector3 Retargeter::ModelToFight(const Vector3& p) const {
        return yaw_ * (p * scale_);
    }

    bool Retargeter::Build(const Rig& rig, const ModelBinding& binding, const SkinnedModelData& skin, std::string* error) {
        ready_ = false;
        skin_ = &skin;
        const int n = static_cast<int>(skin.bones.size());
        if (n == 0 || skin.bindWorld.size() < static_cast<size_t>(n)) {
            if (error) *error = "ボーンがありません";
            return false;
        }
        yaw_ = Quaternion::MakeRotateAxisAngleQuaternion(Vector3(0.0f, 1.0f, 0.0f), binding.yaw * kDegToRad);
        scale_ = binding.scale;
        fitIK_ = binding.fitIK;

        // 部位 ⇔ ボーン
        partBone_.fill(-1);
        bonePart_.assign(n, -1);
        int mapped = 0;
        for (int p = 0; p < kPartCount; ++p) {
            if (binding.bones[p].empty()) continue;
            for (int b = 0; b < n; ++b) {
                if (skin.bones[b].name == binding.bones[p] && bonePart_[b] < 0) {
                    partBone_[p] = b;
                    bonePart_[b] = p;
                    ++mapped;
                    break;
                }
            }
        }
        if (mapped == 0) {
            if (error) *error = "部位に当てたボーンがありません (自動で当てはめるか、手で選んでください)";
            return false;
        }

        // 親が先の順番
        order_.clear();
        std::vector<char> done(n, 0);
        for (int guard = 0; guard < n + 1 && static_cast<int>(order_.size()) < n; ++guard) {
            for (int b = 0; b < n; ++b) {
                if (done[b]) continue;
                const int parent = skin.bones[b].parent;
                if (parent < 0 || parent >= n || done[parent]) {
                    order_.push_back(b);
                    done[b] = 1;
                }
            }
        }

        // バインドポーズ (キャラの空間)
        bindPos_.resize(n);
        bindRot_.resize(n);
        bindScale_.resize(n);
        for (int b = 0; b < n; ++b) {
            const Matrix4x4& m = skin.bindWorld[b];
            Vector3 axes[3];
            for (int r = 0; r < 3; ++r) {
                axes[r] = Vector3(m.m[r][0], m.m[r][1], m.m[r][2]);
                const float length = Vector3::Length(axes[r]);
                (r == 0 ? bindScale_[b].x : r == 1 ? bindScale_[b].y : bindScale_[b].z) = length;
                axes[r] = SafeNormalize(axes[r], r == 0 ? Vector3(1, 0, 0) : r == 1 ? Vector3(0, 1, 0) : Vector3(0, 0, 1));
            }
            // 行ベクトルの行列 : 行が回した後の軸
            bindRot_[b] = Quaternion::Normalize(yaw_ * FromBasis(axes[0], axes[1], axes[2]));
            bindPos_[b] = ModelToFight(Vector3(m.m[3][0], m.m[3][1], m.m[3][2]));
        }
        localPos_.assign(n, Vector3());
        localRot_.assign(n, Quaternion::IdentityQuaternion());
        for (int b = 0; b < n; ++b) {
            const int parent = skin.bones[b].parent;
            if (parent < 0 || parent >= n) continue;
            const Quaternion inv = Quaternion::Inverse(bindRot_[parent]);
            localPos_[b] = inv * (bindPos_[b] - bindPos_[parent]);
            localRot_[b] = Quaternion::Normalize(inv * bindRot_[b]);
        }

        // 部位ごとの合わせた向き
        auto firstChild = [&](int bone) {
            for (int b = 0; b < n; ++b) if (skin.bones[b].parent == bone) return b;
            return -1;
        };
        for (int p = 0; p < kPartCount; ++p) {
            offset_[p] = Quaternion::IdentityQuaternion();
            const int b = partBone_[p];
            if (b < 0) continue;
            // ボーンの向き : 鎖の次の部位のボーンへ。無ければ最初の子のボーンへ
            Vector3 d;
            int next = -1;
            switch (p) {
            case Torso: next = partBone_[Head]; break;
            case UpperArmL: next = partBone_[ForearmL]; break;
            case ForearmL: next = partBone_[FistL]; break;
            case UpperArmR: next = partBone_[ForearmR]; break;
            case ForearmR: next = partBone_[FistR]; break;
            case ThighL: next = partBone_[ShinL]; break;
            case ShinL: next = partBone_[FootL]; break;
            case ThighR: next = partBone_[ShinR]; break;
            case ShinR: next = partBone_[FootR]; break;
            default: break;
            }
            if (next < 0) next = firstChild(b);
            if (next >= 0 && Vector3::Length(bindPos_[next] - bindPos_[b]) > 1.0e-4f) {
                d = bindPos_[next] - bindPos_[b];
            } else {
                // 先のボーンが無い (頭・手の先・足の先) : 人形の決まった向き
                d = (p == FootL || p == FootR) ? Vector3(1.0f, 0.0f, 0.0f) : (p == Torso || p == Head) ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(0.0f, -1.0f, 0.0f);
            }
            if (p == FootL || p == FootR) d.y = 0.0f;       // 足は地面に平らな向きを基準にする
            const Vector3 twist = (p == FootL || p == FootR) ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
            const Quaternion calibration = AlignAxes(PartAxis(p), PartTwist(p), d, twist);
            offset_[p] = Quaternion::Normalize(Quaternion::Inverse(calibration) * bindRot_[b]);
        }

        // IK の長さ (モデル)
        for (int l = 0; l < kLimbCount; ++l) {
            const LimbInfo& li = GetLimbInfo(l);
            const int u = partBone_[li.upper], m = partBone_[li.lower], e = partBone_[li.end];
            modelUpper_[l] = (u >= 0 && m >= 0) ? Vector3::Length(bindPos_[m] - bindPos_[u]) : 0.0f;
            modelLower_[l] = (m >= 0 && e >= 0) ? Vector3::Length(bindPos_[e] - bindPos_[m]) : 0.0f;
        }
        torsoRest_ = rig.parts[Torso].joint;
        rot_.assign(n, Quaternion::IdentityQuaternion());
        pos_.assign(n, Vector3());
        ready_ = true;
        return true;
    }

    // ================================================================
    // 写す
    // ================================================================
    void Retargeter::Apply(const Rig& rig, const PoseResult& pose, std::vector<Matrix4x4>& boneWorld) {
        if (!ready_ || !skin_) return;
        const int n = static_cast<int>(bindPos_.size());
        const Vector3 rootDelta = pose.parts[Torso].position - torsoRest_;     // 人形の腰が動いた分 (しゃがみ・移動)

        // 向きと位置 (当てたボーンは部位の向き、当てていないボーンは親について動く)
        auto solveChain = [&]() {
            for (int b : order_) {
                const int parent = skin_->bones[b].parent;
                const bool hasParent = parent >= 0 && parent < n;
                const int part = bonePart_[b];
                if (part < 0) rot_[b] = hasParent ? Quaternion::Normalize(rot_[parent] * localRot_[b]) : bindRot_[b];
                if (part == Torso || !hasParent) pos_[b] = bindPos_[b] + rootDelta;
                else pos_[b] = pos_[parent] + rot_[parent] * localPos_[b];
            }
        };
        for (int b = 0; b < n; ++b) {
            const int part = bonePart_[b];
            if (part >= 0) rot_[b] = Quaternion::Normalize(pose.parts[part].rotation * offset_[part]);
        }
        solveChain();

        // IK : 手首・足首をモデルの長さで合わせ直す
        if (fitIK_) {
            for (int l = 0; l < kLimbCount; ++l) {
                const LimbInfo& li = GetLimbInfo(l);
                const int u = partBone_[li.upper], m = partBone_[li.lower], e = partBone_[li.end];
                if (u < 0 || m < 0 || e < 0 || modelUpper_[l] <= 0.0f || modelLower_[l] <= 0.0f) continue;
                const float editorLength = rig.parts[li.upper].length + rig.parts[li.lower].length;
                const float ratio = editorLength > 1.0e-4f ? (modelUpper_[l] + modelLower_[l]) / editorLength : 1.0f;
                const Vector3 S = pos_[u];
                const Vector3 target = S + (pose.parts[li.end].position - pose.parts[li.upper].position) * ratio;
                Quaternion upperRot, lowerRot;
                Vector3 elbow;
                SolveTwoBone(S, target, modelUpper_[l], modelLower_[l], pos_[m] - S, upperRot, lowerRot, elbow);
                const Vector3 wrist = elbow + SafeNormalize(target - elbow, Vector3(0.0f, -1.0f, 0.0f)) * modelLower_[l];
                // 上の骨 : ひじへの向きを最短の回転で直す (ねじれはそのまま)
                const Quaternion d1 = FromTo(pos_[m] - S, elbow - S);
                rot_[u] = Quaternion::Normalize(d1 * rot_[u]);
                // 下の骨 : 上を回した後の向きから、手首への向きへ
                const Vector3 lowerDir = d1 * (pos_[e] - pos_[m]);
                const Quaternion d2 = FromTo(lowerDir, wrist - elbow);
                rot_[m] = Quaternion::Normalize(d2 * d1 * rot_[m]);
                // 位置を合わせる (この後 solveChain で子もそろう)
                pos_[m] = elbow;
                pos_[e] = wrist;
            }
            solveChain();
        }

        // モデルの空間の行列にする
        boneWorld.resize(n);
        const Quaternion toModel = Quaternion::Inverse(yaw_);
        const float invScale = scale_ > 1.0e-6f ? 1.0f / scale_ : 1.0f;
        for (int b = 0; b < n; ++b) {
            const Quaternion r = Quaternion::Normalize(toModel * rot_[b]);
            const Vector3 p = (toModel * pos_[b]) * invScale;
            const Vector3 ax = r * Vector3(1.0f, 0.0f, 0.0f), ay = r * Vector3(0.0f, 1.0f, 0.0f), az = r * Vector3(0.0f, 0.0f, 1.0f);
            Matrix4x4& out = boneWorld[b];
            out.m[0][0] = ax.x * bindScale_[b].x; out.m[0][1] = ax.y * bindScale_[b].x; out.m[0][2] = ax.z * bindScale_[b].x; out.m[0][3] = 0.0f;
            out.m[1][0] = ay.x * bindScale_[b].y; out.m[1][1] = ay.y * bindScale_[b].y; out.m[1][2] = ay.z * bindScale_[b].y; out.m[1][3] = 0.0f;
            out.m[2][0] = az.x * bindScale_[b].z; out.m[2][1] = az.y * bindScale_[b].z; out.m[2][2] = az.z * bindScale_[b].z; out.m[2][3] = 0.0f;
            out.m[3][0] = p.x; out.m[3][1] = p.y; out.m[3][2] = p.z; out.m[3][3] = 1.0f;
        }
    }

    // ================================================================
    // 人形の寸法をモデルから
    // ================================================================
    bool FitRigToModel(Rig& rig, const ModelBinding& binding, const SkinnedModelData& skin) {
        Retargeter r;
        if (!r.Build(rig, binding, skin)) return false;
        const std::vector<Vector3>& p = r.BindPositions();
        auto at = [&](int part, Vector3& out) {
            const int b = r.BoneOfPart(part);
            if (b < 0) return false;
            out = p[b];
            return true;
        };
        Vector3 hips;
        if (!at(Torso, hips)) return false;
        rig.parts[Torso].joint = Vector3(0.0f, hips.y, 0.0f);
        Vector3 head;
        if (at(Head, head)) {
            rig.parts[Head].joint = Vector3(0.0f, std::max(0.1f, head.y - hips.y), 0.0f);
            rig.parts[Torso].length = std::max(0.1f, head.y - hips.y - 0.04f);
        }
        // 腕・脚 : 付け根の位置と長さ (左右それぞれ)
        for (int l = 0; l < kLimbCount; ++l) {
            const LimbInfo& li = GetLimbInfo(l);
            Vector3 a, b, c;
            const bool hasA = at(li.upper, a), hasB = at(li.lower, b), hasC = at(li.end, c);
            if (hasA) rig.parts[li.upper].joint = Vector3(0.0f, a.y - hips.y, a.z - hips.z);
            if (hasA && hasB) rig.parts[li.upper].length = std::max(0.05f, Vector3::Length(b - a));
            if (hasB && hasC) rig.parts[li.lower].length = std::max(0.05f, Vector3::Length(c - b));
            if ((l == LegL || l == LegR) && hasC) rig.parts[li.end].length = std::max(0.03f, c.y);   // 足首の高さ
        }
        (void)binding;
        return true;
    }

} // namespace EGGEngine::Fight
