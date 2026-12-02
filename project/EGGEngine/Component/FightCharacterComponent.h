#pragma once
// ============================================================
// FightCharacter : 格ゲーキャラメーカーで作ったキャラ (.fchar.json) を、ゲームの中で動かすコンポーネント
//
//   ボーン付きのモデル (FBX) を表示しているオブジェクトに付ける。Play 中、技のポーズをモデルのボーンに写して描く
//   (ポーズ → FightRetarget → SkinnedModelInstance::SetBoneWorld。SceneObjectManager::PrepareSkin から呼ばれる)。
//   ModelAnimator と一緒に付いていたら、こちらが先 (ModelAnimator のクリップは使わない)。
//
//   ■Inspector
//     character   : キャラのファイル (resources/Characters/〇〇.fchar.json)
//     action      : Play を始めたときの技 (空 = Idle)。ループしない技は、終わったら Idle に戻る
//     useMotion   : 技の移動 (歩き・ジャンプ・ダッシュ) でオブジェクトを動かす (横は X、上は Y)
//     facingRight : 右 (+X) を向く。左向きにすると左右を反転して動く
//
//   ■向き : モデルの前を +X に向ける回転 (キャラの「モデル」の設定の yaw) を、オブジェクトの回転の後ろに掛ける。
//     オブジェクトの回転を 0 にしておけば、右向きのキャラになる
//
//   ■コードから
//     auto* fc = FindComponent<FightCharacterComponent>(owner);
//     fc->Play("5LP");                 // 名前で技を始める
//     fc->SetFacingRight(false);
//     fc->State()                      // 位置・速さ・今の技とフレーム (FightMotion の FighterState)
//   ■KeyInput / スクリプトの ExecuteAction から : value > 0 で action の技を最初から
// ============================================================
#include <memory>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/FightCharacter/FightMotion.h"
#include "EGGEngine/FightCharacter/FightRetarget.h"

namespace EGGEngine {

    class Model;

    class FightCharacterComponent final : public ActionComponent {
    public:
        void Start() override;
        void Update(float dt) override;
        void Reflect(PropertyVisitor& v) override;
        void Execute(float value, float dt) override;

        // 名前で技を始める (見つからなければ false)
        bool Play(const std::string& name);
        void SetFacingRight(bool right);
        bool IsFacingRight() const { return facingRight_; }
        const Fight::FighterState& State() const { return state_; }
        const Fight::Character* GetCharacter() const { return loaded_ ? &character_ : nullptr; }

        // 今のポーズのボーンのワールド行列 (モデルのローカル空間)。作れなければ false (SceneObjectManager が描く前に呼ぶ)
        bool BuildBoneWorld(const Model& model, std::vector<Matrix4x4>& out);

    private:
        bool Load();
        void ApplyTransform();

        std::string characterPath_;
        std::string action_;
        bool useMotion_ = true;
        bool facingRight_ = true;

        // 実行時
        bool loaded_ = false;
        std::string loadedPath_;
        Fight::Character character_;
        Fight::FighterState state_;
        float time_ = 0.0f;
        Vector3 origin_{ 0.0f, 0.0f, 0.0f };
        Quaternion baseRotation_;
        Fight::Retargeter retargeter_;
        const Model* retargetModel_ = nullptr;
        std::vector<std::string> actionNames_;
    };

} // namespace EGGEngine
