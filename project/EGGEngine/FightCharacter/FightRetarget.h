#pragma once
// ============================================================
// FightRetarget : エディタで作った箱の人形の動きを、ボーン付きのモデル (FBX) に写す (リターゲット)
//
//   ■対応表 (ModelBinding::bones) : 14 の部位それぞれに、モデルのどのボーンを当てるか
//     ・GuessBones で名前から自動で当てはめる (Mixamo の LeftArm / Blender の upper_arm.L / VRoid の J_Bip_L_UpperArm など)
//     ・胴は腰のボーン (Hips / pelvis)。背骨・首・指など当てていないボーンは、親について動く (バインドポーズの形のまま)
//
//   ■合わせた向き (キャリブレーション。Build で 1 回)
//     モデルは T ポーズなど、人形と違う形で作られている。部位ごとに「人形の部位を、モデルのバインドポーズのボーンの向きに
//     合わせたときの向き」C を求め、毎フレーム
//         ボーンの向き = 部位の今の向き × C の逆 × ボーンのバインドの向き
//     にする。部位の向きを C に合わせる回転は、部位の伸びる軸 (腕・脚は -Y、胴・頭は +Y、足は +X) をボーンの向き
//     (次のボーンへの向き) にそろえ、ねじれはキャラの前 (+X。足は上 +Y) にそろえて決める
//
//   ■位置 : ボーンの長さはモデルのまま (親の位置 + 親の向き × バインドの親からのずれ)。腰だけ人形の胴の動きの分ずらす
//   ■IK (fitIK) : 腕・脚の長さがモデルと人形で違うと、手足が目標からずれる。手首・足首の目標を長さの比で直して、
//     モデルの長さで 2 本の骨の IK を解き直す (ひじ・ひざは向きを保ったまま、骨の向きを最短の回転で直す)
//
//   ■空間 : キャラの空間 (+X が前、+Y が上、足元が原点) ⇔ モデルの空間は、yaw (Y 軸の回転) と scale でつなぐ
//   ■FitRigToModel : モデルのボーンの位置から、人形の寸法 (腰の高さ・肩・股関節・腕と脚の長さ) を取る。当たり判定もモデルに合う
// ============================================================
#include <array>
#include <string>
#include <vector>

#include "EGGEngine/FightCharacter/FightRig.h"
#include "EGGEngine/Model/SkeletalAnimation.h"

namespace EGGEngine::Fight {

    // ボーンの名前から、部位ごとのボーンを当てはめる (見つからない部位は空)
    std::array<std::string, kPartCount> GuessBones(const SkinnedModelData& skin);

    class Retargeter {
    public:
        // 対応表と合わせた向きを作る。当てられた部位が 1 つも無ければ false
        bool Build(const Rig& rig, const ModelBinding& binding, const SkinnedModelData& skin, std::string* error = nullptr);
        bool IsReady() const { return ready_; }
        const SkinnedModelData* Skin() const { return skin_; }

        // ポーズ (SolvePose の結果。キャラの空間) から、モデルのボーンのワールド行列 (モデルのローカル空間) を作る
        void Apply(const Rig& rig, const PoseResult& pose, std::vector<Matrix4x4>& boneWorld);

        // 最後の Apply のボーンの位置 (キャラの空間。表示用)
        const std::vector<Vector3>& Positions() const { return pos_; }
        // バインドポーズのボーンの位置 (キャラの空間)
        const std::vector<Vector3>& BindPositions() const { return bindPos_; }
        // モデルの空間 → キャラの空間の点 (頂点の表示用)
        Vector3 ModelToFight(const Vector3& p) const;
        int BoneOfPart(int part) const { return partBone_[part]; }

    private:
        bool ready_ = false;
        const SkinnedModelData* skin_ = nullptr;
        Quaternion yaw_;            // モデルの空間 → キャラの空間の回転
        float scale_ = 1.0f;
        bool fitIK_ = true;

        std::array<int, kPartCount> partBone_{};    // 部位 → ボーン (-1 = 無し)
        std::vector<int> bonePart_;                 // ボーン → 部位 (-1 = 当てていない)
        std::vector<int> order_;                    // 親が先になる順番
        std::vector<Vector3> bindPos_;              // バインドポーズ (キャラの空間)
        std::vector<Quaternion> bindRot_;
        std::vector<Vector3> bindScale_;            // ボーンの行列の各軸の長さ (FBX の単位の拡大を保つ)
        std::vector<Vector3> localPos_;             // 親の空間での位置 (バインド)
        std::vector<Quaternion> localRot_;          // 親から見た向き (バインド)
        std::array<Quaternion, kPartCount> offset_; // 部位の向き → ボーンの向き (C の逆 × バインド)
        std::array<float, kLimbCount> modelUpper_{}, modelLower_{};
        Vector3 torsoRest_;                         // 人形の胴の関節 (腰) の位置 (ずれを測る基準)

        // Apply の作業用
        std::vector<Quaternion> rot_;
        std::vector<Vector3> pos_;
    };

    // モデルのボーンから人形の寸法を取る (当てていない部位はそのまま)。できたら true
    bool FitRigToModel(Rig& rig, const ModelBinding& binding, const SkinnedModelData& skin);

} // namespace EGGEngine::Fight
