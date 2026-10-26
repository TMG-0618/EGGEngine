#pragma once
// ============================================================
// HunterCombo : モンキーハンターのプレイヤー (太刀) の技の表と、つながり方
//   エンジンに依存しない (単体でテストできる) ように、技のデータと判定だけをここに置く。
//   動かすのは HunterPlayerController。
//
//   ■入力
//     攻撃1 (U / Y)  攻撃2 (I / B)  攻撃3 (O / RT)
//     攻撃1+2 同時押し : 切り払い下がり (FadeSlash)
//     攻撃3+1 同時押し : 強化中だけ、突進突き → 当たれば飛び上がる → 空中で攻撃ボタンを押すと兜割り (押さなければそのまま着地)
//                      攻撃3 を押しっぱなしにしたまま攻撃1 を押しても出る。兜割りを振ると強化状態は終わる
//   ■つながり (攻撃3 / 1+2 同時押し / ローリングは、どの技の後からでもつながる)
//     1 > 1 > 1 : 縦斬り → 縦斬り → 逆袈裟斬り (3 回目は締めの技)
//   ■後隙 : どの技にも、振り終えてから構えに戻るまでの後隙がある (cancelTime 〜 duration)。
//           後隙は「次の技」か「ローリング」でだけ切り上げられる (締めの技はローリングだけ)。歩きでは切り上げられない
//     1 > 2 > 1 : 縦斬り → 突き → 切り上げ (切り上げは締めの技)
//     2 > 1     : 突き → 切り上げ
//     締めの技 (finisher) の後は、体勢を戻すまで攻撃できない。ローリングだけできる
//     3         : 鬼刃ゲージが 2/3 以上なら 大きな横なぎ (強化状態に入る。ゲージを 2/3 使う)
//                 足りなければ 小さな横なぎ (威力・範囲は控えめ。締めの技なので、振り終えるまで攻撃できない)
// ============================================================
#include <cstdint>
#include <vector>

namespace EGGEngine {
namespace Hunter {

    // 鬼刃ゲージ (0 〜 1) のうち、強化に使う量
    constexpr float kSpiritCost = 2.0f / 3.0f;

    // 兜割りの着地 (HelmLand) : 着地した所に赤い一閃が縦に入り、少し遅れて連続で当たる
    //   着地の当たり判定 (0 〜 0.12 秒) で相手を捕まえておき、kHelmSlashDelay 秒から kHelmSlashInterval 秒おきに kHelmSlashCount 回ダメージ
    //   1 回のダメージは HelmLand の damage
    constexpr float kHelmSlashDelay = 0.30f;
    constexpr float kHelmSlashInterval = 0.07f;
    constexpr int kHelmSlashCount = 5;
    constexpr float HelmSlashTime(int index) { return kHelmSlashDelay + kHelmSlashInterval * static_cast<float>(index); }

    enum class Move : uint8_t {
        None,
        Vertical1,      // 縦斬り
        Vertical2,      // 縦斬り (2 回目)
        Vertical3,      // 縦斬り (3 回目。重い)
        Thrust,         // 突き
        Rising,         // 切り上げ
        FadeSlash,      // 切り払いながら後ろへ下がる (1+2 同時押し)
        SpiritBig,      // 大きな横なぎ (ゲージ 2/3 以上の攻撃3。強化状態に入る)
        SpiritWeak,     // 小さな横なぎ (ゲージが足りないときの攻撃3。範囲が狭く、後隙あり)
        ThrustDash,     // 突進突き (強化中の 3+1)
        HelmLeap,       // 突進突きが当たった後、飛び上がる
        HelmFall,       // 兜割り : 落ちながら斬る
        HelmLand,       // 兜割り : 着地の斬り
        Count
    };

    enum class Command : uint8_t { None, Attack1, Attack2, Attack3, Fade, ThrustDash, Roll };

    // 攻撃判定の種類 (シーンの子オブジェクトに対応)
    enum class Hitbox : uint8_t { None, Front, Thrust, Wide, Helm, Sweep };

    // 姿勢のキー
    //   angle : 刀の向き (度。胴体から見て)。0 = 真上、90 = 正面に水平、180 = 真下、マイナスは背中側
    //   sweep : 刀を横に振る角度 (度)。0 = 正面、90 = カメラ側
    //   reach : 持ち手を前に出す量 (突き用。モデルの単位)
    //   lean  : 胴体の傾き (度)。マイナスで前かがみ
    //   lunge : 踏み込み (0 = 構え、1 = 大きく踏み込んで腰を落とす)
    //   hand  : 両手の真ん中の位置を、キーで直接決める (胴体の空間。-X がキャラの右、-Z が前)。
    //           handWeight = 1 で hand の位置、0 で刀の角度から決まるいつもの位置 (間は混ぜる)。
    //           省略すると 0 (いつもの位置)。刀を背中へ大きく回すなど、腕ごと大きく動かしたい技で使う
    //   crouch : 膝を曲げて腰を落とす量 (0 = 普通、1 = しゃがみと同じ)。lunge と違って足の幅はほとんど変えない。省略すると 0
    //   ※刀の向きは胴体から見た角度なので、地面に対する角度は angle - lean になる (lean -30 で angle 60 なら地面と平行)
    struct BladeKey {
        float time; float angle; float sweep; float reach; float lean; float lunge;
        float handWeight = 0.0f; float handX = 0.0f, handY = 0.0f, handZ = 0.0f;
        float crouch = 0.0f;
    };

    struct MoveData {
        const char* name;
        float duration;         // 技の長さ (秒。attackSpeed で全体の速さを変えられる)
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
        bool finisher;          // 締めの技 : 振り切って体勢を戻すまで攻撃できない (ローリングだけできる)
        std::vector<BladeKey> keys;
    };

    inline const MoveData& GetMove(Move move) {
        static const MoveData kNone{ "None", 0.0f, 0.0f, 0.0f, 0.0f, Hitbox::None, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false,
            { { 0.0f, 110.0f, 15.0f, 0.0f, -8.0f, 0.1f } } };
        static const MoveData kMoves[] = {
            kNone,
            //  name          dur   cancel hitS  hitE  hitbox          dmg   gauge  multi hitStop step  stepS stepE spin  finisher
            // 縦斬り : 構えから、両手ごと刀を体の右を通して水平に後ろへ回し (右腰の後ろ)、右肩の後ろで担いで振りかぶり、
            //   頭の上を通して前へ振り下ろす。腕全体で大きく回す (手の位置はキーの hand で決める)
            //   刀は背丈より長いので、後ろへ回すときは下を通さず横を通す (下を通すと地面に刺さる)。
            //   後ろ向きは「角度を前のまま sweep 180 (後ろへ向ける)」で表し、真上で sweep 0 の表し方に持ち替える
            //   手の位置は「柄が体に入らない・両腕が届く・切っ先が地面に刺さらない」を満たすように計算で選んだ
            //   振り下ろしてから振り切るまでは sweep 0 (刀を横に倒さない)。腰を前に倒して膝を曲げ、刀を地面と平行に止める
            //   (振り切りは lean -32 / angle 58 で、地面に対して 90 度 = 水平)。両手は体の右側 (handX -0.85) で持ち、
            //   柄の端が胴体を避ける・両腕が届く (2.3 以内)・左手が胴体から 1.1 以上離れる、を計算で確かめた位置にした。
            //   踏み込みは入力で変わる (HunterPlayerController : 前を押していれば 2 歩踏み込む、押していなければほぼその場)
            { "Vertical1",  0.80f, 0.54f, 0.34f, 0.46f, Hitbox::Front,  26.0f, 0.08f, 0.0f, 0.06f, 0.35f, 0.32f, 0.44f, 0.0f, false,
              { { 0.00f,  110.0f,   70.0f, 0.0f,   -8.0f, 0.10f,  1.0f,  0.00f,  1.80f, -1.80f },  // 構え
                { 0.08f,  100.0f,  100.0f, 0.0f,   -4.0f, 0.05f,  1.0f, -0.90f,  1.90f, -1.20f },  // 刀を右へ回す
                { 0.15f,   80.0f,  180.0f, 0.0f,   -2.0f, 0.05f,  1.0f, -1.00f,  1.95f, -0.10f },  // 右腰の後ろへ引く (刀は後ろ向きに水平)
                { 0.23f,   60.0f,  180.0f, 0.0f,    8.0f, 0.00f,  1.0f, -0.97f,  3.00f,  0.27f },  // 右肩の後ろで担ぐ
                { 0.30f,    0.0f,  180.0f, 0.0f,   10.0f, 0.10f,  1.0f, -0.64f,  3.30f, -0.94f },  // 頭の上
                { 0.31f,    0.0f,    0.0f, 0.0f,   10.0f, 0.10f,  1.0f, -0.64f,  3.30f, -0.94f },  // 頭の上 (真上なので、ここで向きの表し方を持ち替える)
                { 0.34f,   40.0f,    0.0f, 0.0f,   -4.0f, 0.45f,  1.0f, -0.73f,  2.42f, -1.53f },  // 振り下ろしの途中
                { 0.38f,   50.0f,    0.0f, 0.0f,  -24.0f, 0.80f,  1.0f, -0.75f,  1.60f, -1.55f, 0.10f },  // 前へ振り下ろす (腰を前へ倒し始める)
                { 0.46f,   58.0f,    0.0f, 0.0f,  -32.0f, 0.95f,  1.0f, -0.85f,  1.60f, -1.50f, 0.25f },  // 振り切り : 刀は地面と平行
                { 0.56f,   60.0f,    0.0f, 0.0f,  -30.0f, 0.90f,  1.0f, -0.90f,  1.65f, -1.45f, 0.22f },
                { 0.80f,  110.0f,   70.0f, 0.0f,   -8.0f, 0.15f,  1.0f,  0.00f,  1.80f, -1.80f } } },  // 構えに戻る
            // 縦斬り (2 回目) : 振り切った所から、1 回目と同じように両手ごと後ろへ回して振りかぶり、振り下ろす
            { "Vertical2",  0.78f, 0.52f, 0.33f, 0.45f, Hitbox::Front,  26.0f, 0.08f, 0.0f, 0.06f, 0.35f, 0.31f, 0.43f, 0.0f, false,
              { { 0.00f,   60.0f,    0.0f, 0.0f,  -30.0f, 0.90f,  1.0f, -0.90f,  1.65f, -1.45f, 0.22f },  // 振り切った所
                { 0.07f,  100.0f,  100.0f, 0.0f,   -4.0f, 0.05f,  1.0f, -0.90f,  1.90f, -1.20f },  // 刀を右へ回す
                { 0.14f,   80.0f,  180.0f, 0.0f,   -2.0f, 0.05f,  1.0f, -1.00f,  1.95f, -0.10f },  // 右腰の後ろへ引く (刀は後ろ向きに水平)
                { 0.22f,   60.0f,  180.0f, 0.0f,    8.0f, 0.00f,  1.0f, -0.97f,  3.00f,  0.27f },  // 右肩の後ろで担ぐ
                { 0.29f,    0.0f,  180.0f, 0.0f,   10.0f, 0.10f,  1.0f, -0.64f,  3.30f, -0.94f },  // 頭の上
                { 0.30f,    0.0f,    0.0f, 0.0f,   10.0f, 0.10f,  1.0f, -0.64f,  3.30f, -0.94f },  // 頭の上 (真上なので、ここで向きの表し方を持ち替える)
                { 0.33f,   40.0f,    0.0f, 0.0f,   -4.0f, 0.45f,  1.0f, -0.73f,  2.42f, -1.53f },  // 振り下ろしの途中
                { 0.37f,   50.0f,    0.0f, 0.0f,  -24.0f, 0.80f,  1.0f, -0.75f,  1.60f, -1.55f, 0.10f },  // 前へ振り下ろす
                { 0.45f,   58.0f,    0.0f, 0.0f,  -32.0f, 0.95f,  1.0f, -0.85f,  1.60f, -1.50f, 0.25f },  // 振り切り : 刀は地面と平行
                { 0.55f,   60.0f,    0.0f, 0.0f,  -30.0f, 0.90f,  1.0f, -0.90f,  1.65f, -1.45f, 0.22f },
                { 0.78f,  110.0f,   70.0f, 0.0f,   -8.0f, 0.15f,  1.0f,  0.00f,  1.80f, -1.80f } } },  // 構えに戻る
            // 逆袈裟斬り (1>1>1 の 3 回目) : 振り下ろした体勢から、刀を体の左下 (奥側・低い所) へ回し、
            //   右上 (カメラ側・高い所) へ一気に切り上げる。締めの技
            { "Vertical3",  1.00f, 0.62f, 0.26f, 0.38f, Hitbox::Front,  34.0f, 0.10f, 0.0f, 0.08f, 0.45f, 0.22f, 0.36f, 0.0f, true,
              { { 0.00f, 125.0f, 0.0f, 0.0f, -18.0f, 0.6f }, { 0.12f, 130.0f, -70.0f, 0.0f, -12.0f, 0.3f }, { 0.20f, 132.0f, -75.0f, 0.0f, -8.0f, 0.3f },
                { 0.30f, 60.0f, 20.0f, 0.0f, 6.0f, 0.9f }, { 0.38f, 10.0f, 60.0f, 0.0f, 12.0f, 0.8f }, { 0.58f, -5.0f, 70.0f, 0.0f, 12.0f, 0.6f },
                { 1.00f, 110.0f, 15.0f, 0.0f, -8.0f, 0.1f } } },
            { "Thrust",     0.50f, 0.25f, 0.12f, 0.22f, Hitbox::Thrust, 16.0f, 0.06f, 0.0f, 0.05f, 0.35f, 0.08f, 0.18f, 0.0f, false,
              { { 0.00f, 60.0f, 0.0f, -0.1f, -6.0f, 0.2f }, { 0.08f, 90.0f, 0.0f, -0.35f, 2.0f, 0.1f }, { 0.16f, 90.0f, 0.0f, 0.6f, -12.0f, 0.9f },
                { 0.30f, 90.0f, 0.0f, 0.6f, -12.0f, 0.9f }, { 0.50f, 110.0f, 15.0f, 0.0f, -8.0f, 0.15f } } },
            { "Rising",     0.80f, 0.45f, 0.12f, 0.24f, Hitbox::Front,  20.0f, 0.07f, 0.0f, 0.06f, 0.20f, 0.04f, 0.18f, 0.0f, true,
              { { 0.00f, 90.0f, 0.0f, 0.2f, -8.0f, 0.5f }, { 0.10f, 115.0f, 0.0f, 0.0f, -14.0f, 0.6f }, { 0.24f, -30.0f, 0.0f, 0.0f, 6.0f, 0.3f },
                { 0.45f, -40.0f, 0.0f, 0.0f, 8.0f, 0.2f }, { 0.80f, 110.0f, 15.0f, 0.0f, -8.0f, 0.1f } } },
            { "FadeSlash",  0.60f, 0.36f, 0.08f, 0.21f, Hitbox::Front,  24.0f, 0.07f, 0.0f, 0.06f, -1.90f, 0.10f, 0.42f, 0.0f, false,
              { { 0.00f, 40.0f, 0.0f, 0.0f, -6.0f, 0.0f }, { 0.06f, -20.0f, 0.0f, 0.0f, 0.0f, 0.2f }, { 0.20f, 110.0f, 0.0f, 0.0f, -16.0f, 0.5f },
                { 0.60f, 110.0f, 15.0f, 0.0f, -8.0f, 0.1f } } },
            { "SpiritBig",  0.95f, 0.62f, 0.30f, 0.52f, Hitbox::Wide,   50.0f, 0.00f, 0.0f, 0.12f, 0.40f, 0.20f, 0.45f, 360.0f, false,
              { { 0.00f, 40.0f, 0.0f, 0.0f, -6.0f, 0.0f }, { 0.20f, 90.0f, 0.0f, 0.0f, -8.0f, 0.4f }, { 0.28f, 90.0f, 0.0f, 0.0f, -8.0f, 0.5f },
                { 0.50f, 90.0f, 0.0f, 0.0f, -14.0f, 0.8f }, { 0.95f, 110.0f, 15.0f, 0.0f, -8.0f, 0.15f } } },
            // 小さな横なぎ : 奥から手前へ刀を水平に振る。締めの技 (振り終えるまで攻撃できない。ローリングは cancelTime から)
            { "SpiritWeak", 0.85f, 0.50f, 0.20f, 0.32f, Hitbox::Sweep,  18.0f, 0.00f, 0.0f, 0.05f, 0.25f, 0.12f, 0.30f, 0.0f, true,
              { { 0.00f, 40.0f, 0.0f, 0.0f, -6.0f, 0.0f }, { 0.16f, 95.0f, -75.0f, 0.0f, 4.0f, 0.2f }, { 0.30f, 92.0f, 75.0f, 0.0f, -14.0f, 0.7f },
                { 0.48f, 88.0f, 85.0f, 0.0f, -12.0f, 0.6f }, { 0.85f, 110.0f, 15.0f, 0.0f, -8.0f, 0.1f } } },
            // 突進突き : 0.00〜0.28 で刀を引いて溜める → 一気に踏み込む
            //   刀はキャラから見てまっすぐ前 (地面と水平) に向ける : sweep 0、angle = 90 + lean (地面に対して 90 度)。
            //   刀の角度から手の位置を決めると AutoSweep で刀が横に倒れるので、手の位置をキーで決める (handWeight 1)。
            //   両手は体の右脇 (handX -1.05、腰より上の 1.6) で持ち、柄が胴体の右を抜けるようにする。
            //   手の前後 (handZ -0.7) は、突き出したとき (reach 0.6) に右手が届く (2.38 以内) ように計算で選んだ
            { "ThrustDash", 0.98f, 0.80f, 0.36f, 0.73f, Hitbox::Thrust, 20.0f, 0.00f, 0.0f, 0.06f, 3.60f, 0.32f, 0.68f, 0.0f, false,
              { { 0.00f,  84.0f, 0.0f, -0.2f,  -6.0f, 0.3f,  1.0f, -1.05f, 1.6f, -0.7f },
                { 0.14f, 100.0f, 0.0f, -0.55f, 10.0f, 0.15f, 1.0f, -1.05f, 1.6f, -0.7f },
                { 0.28f, 102.0f, 0.0f, -0.6f,  12.0f, 0.1f,  1.0f, -1.05f, 1.6f, -0.7f },
                { 0.36f,  75.0f, 0.0f, 0.6f,  -15.0f, 1.0f,  1.0f, -1.05f, 1.6f, -0.7f },
                { 0.78f,  75.0f, 0.0f, 0.6f,  -15.0f, 1.0f,  1.0f, -1.05f, 1.6f, -0.7f },
                { 0.98f, 110.0f, 15.0f, 0.0f, -8.0f, 0.15f } } },
            { "HelmLeap",   0.45f, 0.45f, 0.00f, 0.00f, Hitbox::None,    0.0f, 0.00f, 0.0f, 0.00f, 0.00f, 0.00f, 0.00f, 0.0f, false,
              { { 0.00f, 90.0f, 0.0f, 0.3f, -10.0f, 0.5f }, { 0.15f, -30.0f, 0.0f, 0.0f, 10.0f, 0.0f }, { 0.45f, -40.0f, 0.0f, 0.0f, 10.0f, 0.0f } } },
            // 兜割り : 落ちている間の当たり判定は、相手を捕まえるだけ (ダメージは着地の一閃の 5 段ヒットだけ)
            { "HelmFall",   2.00f, 2.00f, 0.00f, 2.00f, Hitbox::Helm,    0.0f, 0.00f, 0.12f, 0.00f, 0.00f, 0.00f, 0.00f, 0.0f, false,
              { { 0.00f, -40.0f, 0.0f, 0.0f, 10.0f, 0.0f }, { 0.10f, 20.0f, 0.0f, 0.0f, -10.0f, 0.0f } } },
            // 兜割りの着地 : 振り下ろした姿勢のまま、一閃の連続ヒット (0.30 〜 0.58 秒) が終わるまで溜めてから戻る
            //   damage は連続ヒット 1 回分 (× kHelmSlashCount)。当たり判定は相手を捕まえるだけ (その瞬間はダメージなし)
            { "HelmLand",   1.15f, 0.75f, 0.00f, 0.12f, Hitbox::Helm,   16.0f, 0.00f, 0.0f, 0.04f, 0.00f, 0.00f, 0.00f, 0.0f, false,
              { { 0.00f, 20.0f, 0.0f, 0.0f, -10.0f, 0.6f }, { 0.08f, 100.0f, 0.0f, 0.0f, -28.0f, 1.0f }, { 0.75f, 100.0f, 0.0f, 0.0f, -26.0f, 1.0f },
                { 1.15f, 110.0f, 15.0f, 0.0f, -8.0f, 0.1f } } },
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

    // 姿勢をキーから求める (キーの間は滑らかに)
    inline BladeKey SampleKey(const MoveData& move, float time) {
        const auto& keys = move.keys;
        if (keys.empty()) return BladeKey{ time, 40.0f, 0.0f, 0.0f, -6.0f, 0.0f };
        if (time <= keys.front().time) return keys.front();
        for (size_t i = 0; i + 1 < keys.size(); ++i) {
            const BladeKey& a = keys[i];
            const BladeKey& b = keys[i + 1];
            if (time > b.time) continue;
            const float span = b.time - a.time;
            float u = span > 1e-5f ? (time - a.time) / span : 1.0f;
            u = u * u * (3.0f - 2.0f * u);
            auto l = [u](float x, float y) { return x + (y - x) * u; };
            return BladeKey{ time, l(a.angle, b.angle), l(a.sweep, b.sweep), l(a.reach, b.reach), l(a.lean, b.lean), l(a.lunge, b.lunge),
                             l(a.handWeight, b.handWeight), l(a.handX, b.handX), l(a.handY, b.handY), l(a.handZ, b.handZ),
                             l(a.crouch, b.crouch) };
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
