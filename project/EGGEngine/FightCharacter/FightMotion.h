#pragma once
// ============================================================
// FightMotion : 格ゲーのキャラの動き (1 フレームずつ) と、攻撃の当たりの判定
//
//   ■1 フレーム (StepFighter)
//     1. 移動キー : 今のフレームに移動キーがあれば、速さを入れる (hold なら次のキーまで毎フレーム保つ)
//        inheritMotion の技 (ジャンプ攻撃) は移動キーを使わず、前の技の速さのまま
//     2. 重力 : 空中で、保つ移動キーが効いていなければ、速さの上向きを gravity / 60 ずつ減らす
//     3. 動かす : 位置 += 速さ / 60 (前は facingRight で向きを変える)
//     4. 地面 : 空中から下向きに y ≦ 0 になったら着地。速さを 0 にして landAction の技へ (空 = Land、無ければ Idle)
//     5. フレームを進める : 最後まで行ったら、ループなら最初へ、空中なら最後のポーズのまま着地を待つ (後隙)、地上なら Idle へ
//
//   ■当たり (CheckHit) : 攻撃する側の今のフレームの 攻撃 / 投げ の四角と、受ける側の やられ の四角が重なるか
//     ・受ける側の無敵 : 打撃 (kInvulnStrike)・投げ (kInvulnThrow)・空中攻撃 (kInvulnAir = 対空無敵)
//       空中攻撃かどうかは、攻撃する側がそのとき空中にいるか (ジャンプ攻撃・空中必殺技・空中投げ)
//     ・投げは、地上の投げは地上の相手、空中投げは空中の相手だけ
//     ・カウンター : 受ける側が攻撃の発生〜持続の間だったら
// ============================================================
#include "EGGEngine/FightCharacter/FightRig.h"

namespace EGGEngine::Fight {

    struct FighterState {
        Vector3 position;           // 足元 (キャラの空間の原点) の位置。y = 0 が地面
        Vector3 velocity;           // 速さ (m / 秒。x は前が +)
        int action = 0;
        int frame = 0;
        bool airborne = false;
        bool facingRight = true;
        bool gravity = false;       // 重力が効いているか
        int holdKey = -1;           // 保っている移動キー (-1 = 無し)
        bool landed = false;        // このフレームに着地した
        bool finished = false;      // 空中の技が終わって、着地を待っている
    };

    int FindAction(const Character& character, const std::string& name);    // 名前で探す (-1 = 無い)
    int IdleActionIndex(const Character& character);                         // Idle (無ければ最初のループする地上の技)

    // 技を始める (inheritMotion なら速さはそのまま)
    void StartAction(const Character& character, FighterState& state, int action);
    // 1 フレーム進める
    void StepFighter(const Character& character, FighterState& state);

    // 今のポーズを解く (位置も入れる。左向きは今は描画側で反転する前提で、ここでは右向きの形)
    void SolveFighter(const Character& character, const FighterState& state, Pose& pose, PoseResult& result);

    // 無敵か
    bool IsInvulnerable(const Action& action, int frame, uint32_t flags);
    // 技が攻撃の発生〜持続の間か (カウンターになる)
    bool IsAttacking(const Action& action, int frame);

    // 移動の技のひな形を足す (無い物だけ。名前で見る) : Crouch (2) / WalkF (6) / WalkB (4) / Jump (8) / JumpF (9) / JumpB (7) /
    // Land (着地) / Dash (66) / Backstep (44)。足した数を返す
    int AddMovementActions(Character& character);

    struct HitResult {
        bool hit = false;
        bool counter = false;
        bool isThrow = false;
        bool airAttack = false;     // 空中攻撃だった
        int box = -1;               // 当たった攻撃の四角の番号
        bool blockedByInvuln = false;   // 重なったが無敵で当たらなかった
    };
    HitResult CheckHit(const Character& attacker, const FighterState& attackerState,
        const Character& defender, const FighterState& defenderState);

} // namespace EGGEngine::Fight
