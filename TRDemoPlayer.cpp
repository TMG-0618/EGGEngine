#include "TRDemoPlayer.h"
#include "EGGEngine/Input/Input.h"
#include "EGGEngine/FightCharacter/NumpadDirection.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include"EGGEngine/Editor/Windows/CharacterEditorWindow/CharacterDataUtility.h"
#include <dinput.h>

using namespace EGGEngine;

TRDemoPlayer::~TRDemoPlayer(){

    delete model_;

}

void TRDemoPlayer::Initialize(const std::string& characterJsonPath)
{
    character_.LoadFromFile(characterJsonPath);
    character_.PlayAction("Neutral"); // 起動直後は待機状態から始める

    if (!character_.GetData().referenceImagePath.empty())
        textureHandle_ = EGGEngine::TextureManager::Load(character_.GetData().referenceImagePath);

    model_ = EGGEngine::Model::Create(); // 仮のモデル

    identityTransform_.Initialize();
    hitboxRenderer_.Initialize();
}

void TRDemoPlayer::HandleInput()
{
    if (!character_.IsActionable())
        return;

    auto* input = EGGEngine::Input::GetInstance();

    bool up = input->IsKeyDown(DIK_UP);
    bool down = input->IsKeyDown(DIK_DOWN);
    bool left = input->IsKeyDown(DIK_LEFT);
    bool right = input->IsKeyDown(DIK_RIGHT);

    NumpadDirection dir = GetNumpadDirection(up, down, left, right, facingRight_);
    Stance stance = StanceFromNumpad(dir);
    character_.SetStance(stance);

    char button = 0;
    if (input->IsKeyTriggered(DIK_J)) button = 'A';
    else if (input->IsKeyTriggered(DIK_K)) button = 'B';
    else if (input->IsKeyTriggered(DIK_L)) button = 'C';
    else if (input->IsKeyTriggered(DIK_U)) button = 'D';

    if (button != 0)
    {
        std::string actionName = MakeButtonLabel(stance, button); // "A" / "2A" / "JA"
        character_.PlayAction(actionName);
    }
}

void TRDemoPlayer::HandleMovement()
{
    if (!character_.IsInNeutral())
        return; // 技再生中は移動不可

    auto* input = EGGEngine::Input::GetInstance();
    WorldTransform& wt = character_.GetWorldTransform();

    if (input->IsKeyDown(DIK_LEFT))
        wt.translate_.x -= moveSpeed_;
    if (input->IsKeyDown(DIK_RIGHT))
        wt.translate_.x += moveSpeed_;
}

void TRDemoPlayer::Update()
{
    character_.CheckForFileUpdate();

    HandleInput();
    HandleMovement();
    character_.Update();

    character_.GetWorldTransform().TransferMatrix();
}

void TRDemoPlayer::Draw(const Camera& camera,const EGGEngine::Light& light)
{
    model_->Draw(character_.GetWorldTransform(), camera, textureHandle_, light,1.0f);
}

void TRDemoPlayer::DrawHitboxDebug(const Camera& camera, const Light& light)
{
    if (!showHitboxDebug_)
        return;

    hitboxRenderer_.ResetFrame();

    // ボディパーツ（緑）
    std::vector<HitboxDebugBox> bodyBoxes;
    for (auto& wb : character_.GetActiveBodyPartsWorld())
        bodyBoxes.push_back({ wb.min, wb.max, Vector4(0.2f, 1.0f, 0.2f, 1.0f) });

    if (!bodyBoxes.empty())
        hitboxRenderer_.Draw(identityTransform_, bodyBoxes, camera, light);

    // 攻撃判定（赤）
    std::vector<HitboxDebugBox> attackBoxes;
    for (auto& wb : character_.GetActiveAttackBoxesWorld())
        attackBoxes.push_back({ wb.min, wb.max, Vector4(1.0f, 0.2f, 0.2f, 1.0f) });

    if (!attackBoxes.empty())
        hitboxRenderer_.Draw(identityTransform_, attackBoxes, camera, light);

    // やられ判定（青）
    std::vector<HitboxDebugBox> hurtBoxes;
    for (auto& wb : character_.GetActiveHurtBoxesWorld())
        hurtBoxes.push_back({ wb.min, wb.max, Vector4(0.2f, 0.4f, 1.0f, 1.0f) });

    if (!hurtBoxes.empty())
        hitboxRenderer_.Draw(identityTransform_, hurtBoxes, camera, light);


}