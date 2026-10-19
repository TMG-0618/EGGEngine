#pragma once
// ============================================================
// SkeletalAnimation : ボーン (スケルトン) とアニメーションのデータ、再生の時間管理、CPU スキニング
//
//   ■データ (FbxLoader が FBX から作る。Model が持つ)
//     SkeletalBone      : ボーン 1 本 (名前・親)
//     SkinWeight        : 頂点 1 つに効くボーン (最大 4 本) とその重み
//     SkeletalClip      : アニメーション 1 本。sampleRate (FBX のフレームレート) ごとに、全ボーンのワールド行列を記録してある
//     SkinnedModelData  : 上をまとめた物。メッシュごとに「バインドポーズ → ボーン」の行列 (逆バインド行列) を持つ
//
//   ■再生 (AnimationPlayer)
//     時間を進める / 止める / ループ (Loop・Once・PingPong) / 速度 (マイナスで逆再生) を管理するだけの小さな構造体。
//     ModelAnimator コンポーネントや、エディタのプレビューが持つ
//
//   ■スキニング
//     スキン行列 = 逆バインド行列 × その時間のボーンのワールド行列 (行ベクトル形式)
//     頂点 = Σ 重み × (バインドポーズの頂点 × スキン行列)  … CPU で計算して、オブジェクトごとの頂点バッファに書く
// ============================================================
#include <cstdint>
#include <string>
#include <vector>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {

    struct SkeletalBone {
        std::string name;
        int parent = -1;        // 親のボーン (-1 = 親なし)
    };

    // 頂点 1 つに効くボーン (最大 4 本。重みの合計は 1)
    struct SkinWeight {
        uint32_t bone[4] = { 0, 0, 0, 0 };
        float weight[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    };

    struct SkeletalClip {
        std::string name;
        float duration = 0.0f;      // 長さ (秒)
        float sampleRate = 60.0f;   // 1 秒に何回記録したか (FBX のフレームレート)
        uint32_t frameCount = 0;
        std::vector<Matrix4x4> boneWorld;   // [frame * boneCount + bone] : そのフレームのボーンのワールド行列
    };

    // メッシュ 1 つ分のスキン (Model の MeshData と同じ順番。スキンの無いメッシュは weights が空)
    struct SkinnedMeshData {
        std::vector<SkinWeight> weights;    // 頂点ごと (MeshData::vertices と同じ数)
        std::vector<Matrix4x4> inverseBind; // ボーンごと : バインドポーズの頂点 → ボーンの空間
    };

    struct SkinnedModelData {
        std::vector<SkeletalBone> bones;
        std::vector<Matrix4x4> bindWorld;       // ボーンごと : バインドポーズでのワールド行列
        std::vector<SkinnedMeshData> meshes;
        std::vector<SkeletalClip> clips;

        int FindClip(const std::string& name) const;
        bool IsMeshSkinned(size_t meshIndex) const { return meshIndex < meshes.size() && !meshes[meshIndex].weights.empty(); }

        // clip の time 秒のボーンのワールド行列 (前後のフレームを補間)。clip が無効ならバインドポーズ
        void SampleBoneWorld(int clip, float time, std::vector<Matrix4x4>& outBoneWorld) const;
        // メッシュ meshIndex のスキン行列 (逆バインド × ボーンのワールド)
        void ComputeSkinMatrices(size_t meshIndex, const std::vector<Matrix4x4>& boneWorld, std::vector<Matrix4x4>& outSkin) const;
    };

    // スキン行列で頂点を動かす (bindVertices と同じ数を out に書く)
    void SkinVertices(const std::vector<VertexData>& bindVertices, const std::vector<SkinWeight>& weights,
        const std::vector<Matrix4x4>& skinMatrices, VertexData* out);

    // ---- 再生の時間管理 ----
    enum class AnimationLoopMode { Loop, Once, PingPong };

    struct AnimationPlayer {
        int clip = -1;
        float time = 0.0f;
        float speed = 1.0f;         // 1 = 等速、2 = 倍速、マイナス = 逆再生
        AnimationLoopMode loop = AnimationLoopMode::Loop;
        bool playing = false;
        bool finished = false;      // Once で最後 (逆再生なら最初) まで行った
        float direction = 1.0f;     // PingPong の向き

        void Play(int clipIndex, float startTime = 0.0f);
        // dt 秒進める (duration = クリップの長さ)
        void Advance(float dt, float duration);
    };

    AnimationLoopMode LoopModeFromName(const std::string& name);
    const std::vector<std::string>& LoopModeNames();

} // namespace EGGEngine
