#pragma once
// ============================================================
// FightCommand : 格ゲーのコマンド (テンキー表記) の読み取りと、入力の履歴からの判定
//
//   ■書き方 (Action::command) : 「方向の部分」+「ボタンの部分」。前 (相手の方) が 6
//       5LP / 2MK / 6HP   : 通常技 (5 は方向を問わない。2 は 1・2・3 のどれでも)
//       236P / 214K / 623P / 41236HP / 63214P / 22P / 421K : 方向を順に入れる技
//       [4]6P / [2]8K     : 溜め技 ([ ] の向きを chargeFrames 以上入れてから、次の向き)。[4] は 1・4・7、[2] は 1・2・3 で溜まる
//       360P              : 1 回転 (前・下・後ろ・上を全部通る)
//     ボタン : LP MP HP LK MK HK / P = どれかのパンチ / K = どれかのキック / PP KK = 2 つ同時 / LP+LK のように + でつなぐ
//     ボタンなし (移動の技) : 2 しゃがみ / 6 4 歩き / 8 9 7 ジャンプ (向きを入れている間成立) / 66 ダッシュ / 44 バックステップ
//       (2 つ以上の向きの物は、最後の向きを入れた瞬間に成立)。ボタンのある技が成立したら、そちらが先
//
//   ■判定 (FindCommand)
//     ・ボタンを押したフレームで調べる。方向は「順番どおりに通ったか」だけを見る (間に別の向きが入ってもよい)
//     ・最後の向きはボタンの buttonBuffer フレーム前まで、全体は motionFrames フレームの中で入れる
//     ・最後の向きは「入れ始めた」フレームから数える (押しっぱなしの間は入れたことにしない)
//     ・いくつも当てはまったら、むずかしいコマンドを優先 (1 回転 > 溜め > 方向の数が多い > 通常技、同じなら方向の指定がある方)。
//       昇龍 (623 / 421) は波動・竜巻 (236 / 214) より先
//     ・キャラが左を向いているときは、左右を入れ替えて調べる (4 ↔ 6、1 ↔ 3、7 ↔ 9)
// ============================================================
#include <cstdint>
#include <string>
#include <vector>

namespace EGGEngine::Fight {

    struct Character;
    enum class Stance : int;

    // ボタン (ビット)
    enum Button : uint32_t {
        kLP = 1u << 0, kMP = 1u << 1, kHP = 1u << 2,
        kLK = 1u << 3, kMK = 1u << 4, kHK = 1u << 5,
        kPunches = kLP | kMP | kHP,
        kKicks = kLK | kMK | kHK,
    };

    // コマンドの入力の猶予 (キャラごと)
    struct InputSettings {
        int chargeFrames = 40;      // 溜めに必要なフレーム
        int motionFrames = 20;      // 方向の部分を入れる時間 (最初の向きからボタンまで)
        int buttonBuffer = 8;       // 最後の向きからボタンまで
    };

    // 読み取ったコマンド
    struct Command {
        enum class Kind { Dir, Charge, Rotation };
        struct Step { Kind kind = Kind::Dir; int dir = 5; };
        std::vector<Step> steps;    // 方向の部分 (順番)
        // ボタン : groups のどれか 1 つの組をそろえて押す。組の中の各要素は「この中のどれか」のビット
        std::vector<uint32_t> buttons;
        bool valid = false;
        std::string error;
        int Priority() const;       // 大きいほど優先
        std::string Describe() const;   // 例 : "↓↘→ + P"
    };
    Command ParseCommand(const std::string& text);

    // 入力の履歴 (1 フレーム 1 つ。古い物から)
    struct InputFrame {
        int dir = 5;                // テンキーの向き (画面の向き。右が 6)
        uint32_t pressed = 0;       // このフレームに押したボタン
        uint32_t held = 0;          // 押しているボタン
    };
    class InputHistory {
    public:
        static constexpr size_t kMax = 180;
        void Push(const InputFrame& frame);
        void Clear() { frames_.clear(); }
        const std::vector<InputFrame>& Frames() const { return frames_; }
    private:
        std::vector<InputFrame> frames_;
    };

    // 左右の向きに合わせた向き (facingRight = false なら左右を入れ替える)
    int FacingDir(int dir, bool facingRight);

    // 1 つのコマンドが、今のフレーム (履歴の最後) に成立したか
    bool MatchCommand(const Command& command, const InputHistory& history, bool facingRight, const InputSettings& settings);

    // 成立した技の番号 (-1 = 無い)。airborne なら空中の技 (stance = Air)、地上なら地上の技だけを調べる。
    // ボタンのある技を先に調べ、無ければボタンなしの技 (移動) を調べる
    int FindCommand(const Character& character, const InputHistory& history, bool facingRight, bool airborne);

} // namespace EGGEngine::Fight
