#include "EGGEngine/Model/SkeletalAnimation.h"

#include <algorithm>
#include <cmath>

namespace EGGEngine {

    int SkinnedModelData::FindClip(const std::string& name) const {
        for (size_t i = 0; i < clips.size(); ++i) if (clips[i].name == name) return static_cast<int>(i);
        return -1;
    }

    void SkinnedModelData::SampleBoneWorld(int clip, float time, std::vector<Matrix4x4>& outBoneWorld) const {
        const size_t boneCount = bones.size();
        if (clip < 0 || clip >= static_cast<int>(clips.size()) || clips[clip].frameCount == 0) {
            outBoneWorld = bindWorld;
            return;
        }
        const SkeletalClip& c = clips[clip];
        outBoneWorld.resize(boneCount);
        // 時間 → フレーム (前後 2 フレームを線形に補間する。60fps 程度で記録してあるので、補間による崩れはほぼ出ない)
        const float position = (std::clamp)(time, 0.0f, c.duration) * c.sampleRate;
        uint32_t frame0 = static_cast<uint32_t>(std::floor(position));
        if (frame0 >= c.frameCount - 1) frame0 = c.frameCount - 1;
        const uint32_t frame1 = (std::min)(frame0 + 1, c.frameCount - 1);
        const float t = (std::clamp)(position - static_cast<float>(frame0), 0.0f, 1.0f);
        const Matrix4x4* a = &c.boneWorld[static_cast<size_t>(frame0) * boneCount];
        const Matrix4x4* b = &c.boneWorld[static_cast<size_t>(frame1) * boneCount];
        for (size_t i = 0; i < boneCount; ++i) {
            Matrix4x4& m = outBoneWorld[i];
            for (int r = 0; r < 4; ++r) for (int col = 0; col < 4; ++col) {
                m.m[r][col] = a[i].m[r][col] + (b[i].m[r][col] - a[i].m[r][col]) * t;
            }
        }
    }

    void SkinnedModelData::ComputeSkinMatrices(size_t meshIndex, const std::vector<Matrix4x4>& boneWorld,
        std::vector<Matrix4x4>& outSkin) const {
        outSkin.resize(bones.size());
        if (meshIndex >= meshes.size()) return;
        const auto& inverseBind = meshes[meshIndex].inverseBind;
        for (size_t i = 0; i < bones.size() && i < inverseBind.size() && i < boneWorld.size(); ++i) {
            // 行ベクトル形式 : 先に逆バインド (バインドポーズの頂点 → ボーンの空間)、次にボーンのワールド行列
            outSkin[i] = Matrix4x4::Multiply(inverseBind[i], boneWorld[i]);
        }
    }

    void SkinVertices(const std::vector<VertexData>& bindVertices, const std::vector<SkinWeight>& weights,
        const std::vector<Matrix4x4>& skinMatrices, VertexData* out) {
        const size_t count = bindVertices.size();
        const size_t boneCount = skinMatrices.size();
        for (size_t v = 0; v < count; ++v) {
            const VertexData& src = bindVertices[v];
            VertexData& dst = out[v];
            dst.texcoord = src.texcoord;
            if (v >= weights.size()) { dst = src; continue; }
            const SkinWeight& w = weights[v];
            float px = 0.0f, py = 0.0f, pz = 0.0f, nx = 0.0f, ny = 0.0f, nz = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const float weight = w.weight[k];
                if (weight <= 0.0f || w.bone[k] >= boneCount) continue;
                const Matrix4x4& m = skinMatrices[w.bone[k]];
                const float x = src.position.x, y = src.position.y, z = src.position.z;
                px += weight * (x * m.m[0][0] + y * m.m[1][0] + z * m.m[2][0] + m.m[3][0]);
                py += weight * (x * m.m[0][1] + y * m.m[1][1] + z * m.m[2][1] + m.m[3][1]);
                pz += weight * (x * m.m[0][2] + y * m.m[1][2] + z * m.m[2][2] + m.m[3][2]);
                const float a = src.normal.x, b = src.normal.y, c = src.normal.z;
                nx += weight * (a * m.m[0][0] + b * m.m[1][0] + c * m.m[2][0]);
                ny += weight * (a * m.m[0][1] + b * m.m[1][1] + c * m.m[2][1]);
                nz += weight * (a * m.m[0][2] + b * m.m[1][2] + c * m.m[2][2]);
            }
            dst.position = { px, py, pz, 1.0f };
            const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
            dst.normal = length > 1e-8f ? Vector3{ nx / length, ny / length, nz / length } : src.normal;
        }
    }

    // ---- 再生 ----
    void AnimationPlayer::Play(int clipIndex, float startTime) {
        clip = clipIndex;
        time = startTime;
        playing = true;
        finished = false;
        direction = 1.0f;
    }

    void AnimationPlayer::Advance(float dt, float duration) {
        if (!playing || duration <= 0.0f) return;
        time += dt * speed * direction;
        switch (loop) {
        case AnimationLoopMode::Loop:
            time = std::fmod(time, duration);
            if (time < 0.0f) time += duration;
            break;
        case AnimationLoopMode::Once:
            if (time >= duration) { time = duration; playing = false; finished = true; }
            else if (time <= 0.0f && speed * direction < 0.0f) { time = 0.0f; playing = false; finished = true; }
            break;
        case AnimationLoopMode::PingPong:
            // 端で向きを変える (行き過ぎた分は折り返す)
            for (int i = 0; i < 4 && (time > duration || time < 0.0f); ++i) {
                if (time > duration) { time = duration - (time - duration); direction = -direction; }
                if (time < 0.0f) { time = -time; direction = -direction; }
            }
            time = (std::clamp)(time, 0.0f, duration);
            break;
        }
    }

    const std::vector<std::string>& LoopModeNames() {
        static const std::vector<std::string> names = { "Loop", "Once", "PingPong" };
        return names;
    }

    AnimationLoopMode LoopModeFromName(const std::string& name) {
        if (name == "Once") return AnimationLoopMode::Once;
        if (name == "PingPong") return AnimationLoopMode::PingPong;
        return AnimationLoopMode::Loop;
    }

} // namespace EGGEngine
