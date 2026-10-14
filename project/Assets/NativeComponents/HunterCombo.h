#pragma once
// ============================================================
// HunterCombo : モンキーハンターのプレイヤー (太刀) の技の表と、つながり方
//   エンジンに依存しない (単体でテストできる) ように、技のデータと判定だけをここに置く。
//   動かすのは HunterPlayerController。
//
//   ■入力
//     攻撃1 (U / Y)  攻撃2 (I / B)  攻撃3 (O / RT)
//     攻撃1+2 同時押し : 切り払い下がり (FadeSlash)
//     攻撃3+1 同時押し : 強化中だけ、突進突き → 当たれば飛び上がって兜割り
//   ■つながり (どの技の後でも、攻撃3 / 1+2 同時押し / ローリングにつながる)
//     1 > 1 > 1 : 縦斬り × 3
//     1 > 2 > 1 : 縦斬り → 突き → 切り上げ
//     2 > 1     : 突き → 切り上げ
//     3         : 鬼刃ゲージが 2/3 以上なら 大きな横なぎ (強化状態に入る。ゲージを 2/3 使う)
//                 足りなければ 小さな鬼刃斬り
// ============================================================
#include <cstdint>
#include <vector>

namespace EGGEngine {
namespace Hunter {

    // 鬼刃ゲージ (0 〜 1) のうち、強化に使う量
    constexpr float kSpiritCost = 2.0f / 3.0f;

    enum class Move : uint8_t {
        None,
        Vertical1,      // 縦斬り
        Vertical2,      // 縦斬り (2 回目)
        Vertical3,      // 縦斬り (3 回目。重い)
        Thrust,         // 突き
        Rising,         // 切り上げ
        FadeSlash,      // 切り払いながら後ろへ下がる (1+2 同時押し)
        SpiritBig,      // 大きな横なぎ (ゲージ 2/3 以上の攻撃3。強化状態に入る)
        SpiritWeak,     // 小さな鬼刃斬り (ゲージが足りないときの攻撃3)
        ThrustDash,     // 突進突き (強化中の 3+1)
        HelmLeap,       // 突進突きが当たった後、飛び上がる
        HelmFall,       // 兜割り : 落ちながら斬る
        HelmLand,       // 兜割り : 着地の斬り
        Count
    };

    enum class Command : uint8_t { None, Attack1, Attack2, Attack3, Fade, ThrustDash, Roll };

    // 攻撃判定の種類 (シーンの子オブジェクトに対応)
    enum class Hitbox : uint8_t { None, Front, Thrust, Wide, Helm };

    // 刀の姿勢のキー
    //   angle : 刀の向き (度)。0 = 真上、90 = 正面に水平、180 = 真下、マイナスは背中側
    //   sweep : 横に振る角度 (度)。0 = 正面、90 = カメラ側、180 = 背中側 (横なぎ用)
    //   reach : 持ち手を前に出す量 (突き用)
    struct BladeKey { float time; float angle; float sweep; float reach; };

    struct MoveData {
        const char* name;
        float duration;         // 技の長さ (秒)
        float cancelTime;       // これ以降、次の技 / ローリングへつなげられる
        float hitStart, hitEnd; // 攻撃判定が出ている間
        Hitbox hitbox;
        float damage;           // 1 ヒットの威力
        float gaugeGain;        // 当たったときに溜まる鬼刃ゲージ
        float multiHitInterval; // 0 より大きいと、判定が出ている間この間隔で何度も当たる
        float hitStop;          // 当たったときに止まる時間 (手応え)
        float stepDistance;     // 技の間に進む距離 (マイナスで後ろへ)
        float stepStart, stepEnd;
        float bodySpin;         // 体を横に回す角度 (横なぎ)
        std::vector<BladeKey> blade;
    };

    inline const MoveData& GetMove(Move move) {
        static const MoveData kNone{ "None", 0.0f, 0.0f, 0.0f, 0.0f, Hitbox::None, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
            { { 0.0f, -35.0f, 0.0f, 0.0f } } };
        static const MoveData kMoves[] = {
            kNone,
            //  name          dur   cancel hitS  hitE  hitbox          dmg   gauge  multi hitStop step  stepS stepE spin
            { "Vertical1",  0.55f, 0.30f, 0.15f, 0.25f, Hitbox::Front,  26.0f, 0.08f, 0.0f, 0.06f, 0.30f, 0.05f, 0.20f, 0.0f,
              { { 0.00f, -35.0f, 0.0f, 0.0f }, { 0.12f, -55.0f, 0.0f, 0.0f }, { 0.22f, 160.0f, 0.0f, 0.0f },
                { 0.40f, 150.0f, 0.0f, 0.0f }, { 0.55f, 125.0f, 0.0f, 0.0f } } },
            { "Vertical2",  0.55f, 0.30f, 0.15f, 0.25f, Hitbox::Front,  26.0f, 0.08f, 0.0f, 0.06f, 0.30f, 0.05f, 0.20f, 0.0f,
              { { 0.00f, 140.0f, 0.0f, 0.0f }, { 0.12f, -45.0f, 0.0f, 0.0f }, { 0.22f, 160.0f, 0.0f, 0.0f },
                { 0.55f, 125.0f, 0.0f, 0.0f } } },
            { "Vertical3",  0.70f, 0.42f, 0.20f, 0.32f, Hitbox::Front,  34.0f, 0.10f, 0.0f, 0.08f, 0.45f, 0.10f, 0.28f, 0.0f,
              { { 0.00f, 140.0f, 0.0f, 0.0f }, { 0.16f, -65.0f, 0.0f, 0.0f }, { 0.30f, 170.0f, 0.0f, 0.0f },
                { 0.50f, 165.0f, 0.0f, 0.0f }, { 0.70f, 130.0f, 0.0f, 0.0f } } },
            { "Thrust",     0.50f, 0.25f, 0.10f, 0.20f, Hitbox::Thrust, 16.0f, 0.06f, 0.0f, 0.05f, 0.35f, 0.04f, 0.14f, 0.0f,
              { { 0.00f, 100.0f, 0.0f, -0.25f }, { 0.10f, 90.0f, 0.0f, 0.55f }, { 0.25f, 90.0f, 0.0f, 0.55f },
                { 0.50f, 95.0f, 0.0f, 0.10f } } },
            { "Rising",     0.55f, 0.30f, 0.10f, 0.22f, Hitbox::Front,  20.0f, 0.07f, 0.0f, 0.06f, 0.20f, 0.04f, 0.16f, 0.0f,
              { { 0.00f, 150.0f, 0.0f, 0.0f }, { 0.08f, 175.0f, 0.0f, 0.0f }, { 0.22f, -15.0f, 0.0f, 0.0f },
                { 0.40f, -25.0f, 0.0f, 0.0f }, { 0.55f, -15.0f, 0.0f, 0.0f } } },
            { "FadeSlash",  0.60f, 0.36f, 0.07f, 0.20f, Hitbox::Front,  24.0f, 0.07f, 0.0f, 0.06f, -1.90f, 0.10f, 0.42f, 0.0f,
              { { 0.00f, -20.0f, 0.0f, 0.0f }, { 0.06f, -50.0f, 0.0f, 0.0f }, { 0.20f, 150.0f, 0.0f, 0.0f },
                { 0.60f, 110.0f, 0.0f, 0.0f } } },
            { "SpiritBig",  0.95f, 0.62f, 0.30f, 0.50f, Hitbox::Wide,   50.0f, 0.00f, 0.0f, 0.12f, 0.40f, 0.20f, 0.45f, 360.0f,
              { { 0.00f, -35.0f, 0.0f, 0.0f }, { 0.20f, 90.0f, 200.0f, 0.0f }, { 0.28f, 90.0f, 200.0f, 0.0f },
                { 0.50f, 90.0f, -40.0f, 0.0f }, { 0.95f, 100.0f, -30.0f, 0.0f } } },
            { "SpiritWeak", 0.60f, 0.34f, 0.18f, 0.30f, Hitbox::Front,  22.0f, 0.00f, 0.0f, 0.06f, 0.25f, 0.10f, 0.25f, 0.0f,
              { { 0.00f, -35.0f, 0.0f, 0.0f }, { 0.14f, -60.0f, 40.0f, 0.0f }, { 0.28f, 140.0f, -20.0f, 0.0f },
                { 0.60f, 120.0f, 0.0f, 0.0f } } },
            { "ThrustDash", 0.70f, 0.70f, 0.08f, 0.45f, Hitbox::Thrust, 20.0f, 0.00f, 0.0f, 0.06f, 3.60f, 0.04f, 0.40f, 0.0f,
              { { 0.00f, 95.0f, 0.0f, -0.30f }, { 0.08f, 90.0f, 0.0f, 0.60f }, { 0.50f, 90.0f, 0.0f, 0.60f },
                { 0.70f, 95.0f, 0.0f, 0.20f } } },
            { "HelmLeap",   0.45f, 0.45f, 0.00f, 0.00f, Hitbox::None,    0.0f, 0.00f, 0.0f, 0.00f, 0.00f, 0.00f, 0.00f, 0.0f,
              { { 0.00f, 90.0f, 0.0f, 0.3f }, { 0.15f, -30.0f, 0.0f, 0.0f }, { 0.45f, -40.0f, 0.0f, 0.0f } } },
            { "HelmFall",   2.00f, 2.00f, 0.00f, 2.00f, Hitbox::Helm,   30.0f, 0.00f, 0.12f, 0.05f, 0.00f, 0.00f, 0.00f, 0.0f,
              { { 0.00f, -40.0f, 0.0f, 0.0f }, { 0.10f, 20.0f, 0.0f, 0.0f } } },
            { "HelmLand",   0.75f, 0.50f, 0.00f, 0.12f, Hitbox::Helm,   60.0f, 0.00f, 0.0f, 0.12f, 0.00f, 0.00f, 0.00f, 0.0f,
              { { 0.00f, 20.0f, 0.0f, 0.0f }, { 0.08f, 175.0f, 0.0f, 0.0f }, { 0.60f, 165.0f, 0.0f, 0.0f },
                { 0.75f, 140.0f, 0.0f, 0.0f } } },
        };
        static_assert(sizeof(kMoves) / sizeof(kMoves[0]) == static_cast<size_t>(Move::Count), "move table size");
        const size_t index = static_cast<size_t>(move);
        return index < static_cast<size_t>(Move::Count) ? kMoves[index] : kNone;
    }

    // 今の技 (なにもしていなければ None) から、入力 command で次に出す技。つながらなければ None
    inline Move NextMove(Move current, Command command, float gauge, bool enhanced) {
        switch (command) {
        case Command::Fade:
            return Move::FadeSlash;
        case Command::ThrustDash:
            if (enhanced) return Move::ThrustDash;
            [[fallthrough]];
        case Command::Attack3:
            return gauge >= kSpiritCost - 1e-4f ? Move::SpiritBig : Move::SpiritWeak;
        case Command::Attack1:
            switch (current) {
            case Move::Vertical1: return Move::Vertical2;
            case Move::Vertical2: return Move::Vertical3;
            case Move::Thrust:    return Move::Rising;
            default:              return Move::Vertical1;
            }
        case Command::Attack2:
            switch (current) {
            case Move::Thrust: return Move::Rising;
            default:           return Move::Thrust;
            }
        default:
            return Move::None;
        }
    }

    // 刀の姿勢をキーから求める (キーの間は滑らかに)
    inline BladeKey SampleBlade(const MoveData& move, float time) {
        const auto& keys = move.blade;
        if (keys.empty()) return BladeKey{ time, -35.0f, 0.0f, 0.0f };
        if (time <= keys.front().time) return keys.front();
        for (size_t i = 0; i + 1 < keys.size(); ++i) {
            const BladeKey& a = keys[i];
            const BladeKey& b = keys[i + 1];
            if (time > b.time) continue;
            const float span = b.time - a.time;
            float u = span > 1e-5f ? (time - a.time) / span : 1.0f;
            u = u * u * (3.0f - 2.0f * u);
            return BladeKey{ time, a.angle + (b.angle - a.angle) * u, a.sweep + (b.sweep - a.sweep) * u, a.reach + (b.reach - a.reach) * u };
        }
        return keys.back();
    }

    // ============================================================
    // 同時押しの見分け
    //   ボタンを押したら少しだけ (window 秒) 待って、その間にもう片方が押されたら同時押しにする
    //   buttons : 1 = 攻撃1、2 = 攻撃2、4 = 攻撃3
    // ============================================================
    class InputCombiner {
    public:
        static constexpr uint8_t kAttack1 = 1, kAttack2 = 2, kAttack3 = 4;

        void Press(uint8_t buttons, float now) {
            if (buttons == 0) return;
            if (pending_ == 0) firstTime_ = now;
            pending_ |= buttons;
        }

        // 確定した入力 (まだ待っている途中なら None)
        Command Poll(float now, bool enhanced) {
            if (pending_ == 0) return Command::None;
            const bool both12 = (pending_ & kAttack1) && (pending_ & kAttack2);
            const bool both31 = (pending_ & kAttack3) && (pending_ & kAttack1);
            const bool timeUp = now - firstTime_ >= window;
            if (!both12 && !both31 && !timeUp) return Command::None;
            Command command = Command::None;
            if (both31) command = enhanced ? Command::ThrustDash : Command::Attack3;
            else if (both12) command = Command::Fade;
            else if (pending_ & kAttack3) command = Command::Attack3;
            else if (pending_ & kAttack1) command = Command::Attack1;
            else if (pending_ & kAttack2) command = Command::Attack2;
            pending_ = 0;
            return command;
        }

        void Clear() { pending_ = 0; }
        float window = 0.08f;

    private:
        uint8_t pending_ = 0;
        float firstTime_ = 0.0f;
    };

} // namespace Hunter
} // namespace EGGEngine
