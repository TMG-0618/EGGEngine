#include "EGGEngine/Component/FightCharacterComponent.h"

#include <cmath>

#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Model/Model.h"

namespace EGGEngine {

    using namespace Fight;

    namespace {
        constexpr float kFcDegToRad = 3.14159265358979f / 180.0f;
    }

    bool FightCharacterComponent::Load() {
        if (loaded_ && loadedPath_ == characterPath_) return true;
        loaded_ = false;
        loadedPath_ = characterPath_;
        actionNames_.clear();
        if (characterPath_.empty()) return false;
        std::string error;
        if (!LoadFile(ProjectPaths::FromUtf8(characterPath_), character_, error)) return false;
        for (const Action& a : character_.actions) actionNames_.push_back(a.name);
        retargetModel_ = nullptr;       // キャラが変わったので作り直す
        loaded_ = true;
        return true;
    }

    void FightCharacterComponent::Reflect(PropertyVisitor& v) {
        v.Asset("character", characterPath_, ".fchar.json");
        // 技の名前はキャラのファイルから (読めなければ自由入力)
        if (v.ShowsUI()) Load();
        if (!actionNames_.empty()) {
            std::vector<std::string> options = actionNames_;
            options.insert(options.begin(), std::string());
            v.Choice("action", action_, options);
        } else {
            v.String("action", action_);
        }
        v.Bool("useMotion", useMotion_);
        v.Bool("facingRight", facingRight_);
    }

    void FightCharacterComponent::Start() {
        Load();
        origin_ = owner.GetPosition();
        baseRotation_ = owner.GetRotationQuaternion();
        state_ = FighterState();
        state_.facingRight = facingRight_;
        time_ = 0.0f;
        if (!loaded_ || character_.actions.empty()) return;
        int index = action_.empty() ? -1 : FindAction(character_, action_);
        if (index < 0) index = IdleActionIndex(character_);
        StartAction(character_, state_, index);
        ApplyTransform();
    }

    bool FightCharacterComponent::Play(const std::string& name) {
        if (!loaded_) return false;
        const int index = FindAction(character_, name);
        if (index < 0) return false;
        StartAction(character_, state_, index);
        return true;
    }

    void FightCharacterComponent::SetFacingRight(bool right) {
        facingRight_ = right;
        state_.facingRight = right;
        ApplyTransform();
    }

    void FightCharacterComponent::Execute(float value, float /*dt*/) {
        if (value > 0.0f) Play(action_.empty() ? std::string("Idle") : action_);
    }

    void FightCharacterComponent::Update(float dt) {
        if (!loaded_ || character_.actions.empty()) return;
        // 60 フレーム / 秒で進める (格ゲーのフレームは固定)
        time_ += dt * 60.0f;
        if (time_ > 5.0f) time_ = 5.0f;
        while (time_ >= 1.0f) {
            time_ -= 1.0f;
            StepFighter(character_, state_);
        }
        ApplyTransform();
    }

    void FightCharacterComponent::ApplyTransform() {
        if (!loaded_) return;
        if (useMotion_) owner.SetPosition(origin_ + Vector3(state_.position.x, state_.position.y, 0.0f));
        // モデルの前を +X に向け、左向きなら反対へ
        const float yaw = character_.model.yaw + (state_.facingRight ? 0.0f : 180.0f);
        const Quaternion turn = Quaternion::MakeRotateAxisAngleQuaternion(Vector3(0.0f, 1.0f, 0.0f), yaw * kFcDegToRad);
        owner.SetRotationQuaternion(Quaternion::Normalize(baseRotation_ * turn));
    }

    bool FightCharacterComponent::BuildBoneWorld(const Model& model, std::vector<Matrix4x4>& out) {
        const SkinnedModelData* skin = model.GetSkin();
        if (!loaded_ || !skin || character_.actions.empty()) return false;
        if (retargetModel_ != &model || retargeter_.Skin() != skin) {
            // 合わせた向きはモデルの前を +X にして作り、結果はモデルの空間に戻して返す (前の向きはオブジェクトの回転で付ける)
            if (!retargeter_.Build(character_.rig, character_.model, *skin)) {
                retargetModel_ = &model;
                return false;
            }
            retargetModel_ = &model;
        }
        if (!retargeter_.IsReady()) return false;
        // ポーズ (キャラの空間。位置はオブジェクトが持つので入れない)
        const Action& a = character_.actions[state_.action];
        const Pose pose = a.keys.empty() ? ToPose(character_.stance) : EvaluatePose(a, character_.rig, static_cast<float>(state_.frame));
        PoseResult result;
        SolvePose(character_.rig, pose, result);
        retargeter_.Apply(character_.rig, result, out);
        return true;
    }

} // namespace EGGEngine
