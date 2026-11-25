#include "FightCommand.h"
#include "FightRig.h"

#include <algorithm>
#include <cctype>

namespace EGGEngine::Fight {

    namespace {
        constexpr int kSimultaneous = 3;    // 2 つ同時押しは、このフレーム数の中で押せばよい
        constexpr int kChargeGrace = 10;    // 溜めをやめてから次の向きまでの猶予

        bool InSet(int dir, int charge) {
            switch (charge) {
            case 4: return dir == 1 || dir == 4 || dir == 7;
            case 6: return dir == 3 || dir == 6 || dir == 9;
            case 2: return dir == 1 || dir == 2 || dir == 3;
            case 8: return dir == 7 || dir == 8 || dir == 9;
            default: return dir == charge;
            }
        }

        uint32_t ButtonFromName(const std::string& name) {
            if (name == "LP") return kLP;
            if (name == "MP") return kMP;
            if (name == "HP") return kHP;
            if (name == "LK") return kLK;
            if (name == "MK") return kMK;
            if (name == "HK") return kHK;
            if (name == "P") return kPunches;
            if (name == "K") return kKicks;
            return 0;
        }

        // requirements のそれぞれに、available の別々のボタンを割り当てられるか
        bool Assign(const std::vector<uint32_t>& requirements, size_t index, uint32_t available) {
            if (index >= requirements.size()) return true;
            for (uint32_t bit = 1; bit <= kHK; bit <<= 1) {
                if ((requirements[index] & bit) && (available & bit)) {
                    if (Assign(requirements, index + 1, available & ~bit)) return true;
                }
            }
            return false;
        }

        bool ButtonsMatch(const std::vector<uint32_t>& requirements, const std::vector<InputFrame>& frames) {
            if (requirements.empty() || frames.empty()) return false;
            const InputFrame& now = frames.back();
            // 今のフレームに、コマンドのボタンのどれかを押していること
            uint32_t any = 0;
            for (uint32_t r : requirements) any |= r;
            if (!(now.pressed & any)) return false;
            if (requirements.size() == 1) return (now.pressed & requirements[0]) != 0;
            // 同時押し : 少し前までに押したボタン (今も押している物)
            uint32_t recent = 0;
            const int n = static_cast<int>(frames.size());
            for (int t = std::max(0, n - kSimultaneous); t < n; ++t) recent |= frames[t].pressed;
            recent &= now.held | now.pressed;
            return Assign(requirements, 0, recent);
        }

        const char* MotionName(const std::string& motion) {
            if (motion == "236") return "波動";
            if (motion == "214") return "竜巻";
            if (motion == "623") return "昇龍";
            if (motion == "421") return "逆昇龍";
            if (motion == "41236") return "半回転";
            if (motion == "63214") return "逆半回転";
            if (motion == "22") return "下下";
            if (motion == "[4]6") return "後ろ溜め前";
            if (motion == "[2]8") return "下溜め上";
            if (motion == "360") return "1 回転";
            if (motion == "66") return "ダッシュ";
            if (motion == "44") return "バックステップ";
            return nullptr;
        }
    }

    // ================================================================
    // 読み取り
    // ================================================================
    Command ParseCommand(const std::string& source) {
        Command c;
        std::string text;
        for (char ch : source) {
            if (ch == ' ' || ch == '\t') continue;
            text += static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
        if (text.empty()) {
            c.error = "コマンドが空です";
            return c;
        }
        size_t i = 0;
        // ---- 方向 ----
        while (i < text.size() && !std::isalpha(static_cast<unsigned char>(text[i]))) {
            const char ch = text[i];
            if (ch == '[') {
                if (i + 2 >= text.size() || text[i + 2] != ']' || text[i + 1] < '1' || text[i + 1] > '9' || text[i + 1] == '5') {
                    c.error = "溜めは [4] や [2] のように書きます";
                    return c;
                }
                c.steps.push_back(Command::Step{ Command::Kind::Charge, text[i + 1] - '0' });
                i += 3;
            } else if (text.compare(i, 3, "360") == 0) {
                c.steps.push_back(Command::Step{ Command::Kind::Rotation, 0 });
                i += 3;
            } else if (ch >= '1' && ch <= '9') {
                c.steps.push_back(Command::Step{ Command::Kind::Dir, ch - '0' });
                ++i;
            } else {
                c.error = std::string("読めない文字があります : ") + ch;
                return c;
            }
        }
        if (c.steps.empty()) c.steps.push_back(Command::Step{ Command::Kind::Dir, 5 });
        for (size_t s = 0; s < c.steps.size(); ++s) {
            const Command::Step& step = c.steps[s];
            if (step.kind == Command::Kind::Charge && (s + 1 >= c.steps.size() || c.steps[s + 1].kind != Command::Kind::Dir)) {
                c.error = "溜めの後には向きを書きます (例 : [4]6)";
                return c;
            }
            if (step.kind == Command::Kind::Rotation && c.steps.size() != 1) {
                c.error = "1 回転 (360) は、ほかの向きと一緒には書けません";
                return c;
            }
            if (step.kind == Command::Kind::Dir && step.dir == 5 && c.steps.size() > 1) {
                c.error = "5 (方向なし) は 1 つだけで使います";
                return c;
            }
        }
        // ---- ボタン ----
        if (i >= text.size()) {
            // ボタンなし : 移動の技 (66 ダッシュ、44 バックステップ、2 しゃがみ、6 歩き、8 ジャンプ など)
            if (c.steps.size() == 1 && c.steps[0].kind == Command::Kind::Dir && c.steps[0].dir == 5) {
                c.error = "ボタンがありません (例 : 236P。移動の技なら 66 / 2 / 8 のように向きだけ)";
                return c;
            }
            c.valid = true;
            return c;
        }
        std::string rest = text.substr(i);
        size_t start = 0;
        while (start <= rest.size()) {
            size_t plus = rest.find('+', start);
            const std::string part = rest.substr(start, plus == std::string::npos ? std::string::npos : plus - start);
            if (part.empty()) {
                c.error = "+ の前後にボタンがありません";
                return c;
            }
            // PP / KK / PPP : 同じ種類を何個
            if (part.find_first_not_of('P') == std::string::npos) {
                for (size_t k = 0; k < part.size(); ++k) c.buttons.push_back(kPunches);
            } else if (part.find_first_not_of('K') == std::string::npos) {
                for (size_t k = 0; k < part.size(); ++k) c.buttons.push_back(kKicks);
            } else {
                const uint32_t b = ButtonFromName(part);
                if (b == 0) {
                    c.error = "ボタンは LP MP HP LK MK HK P K PP KK と書きます : " + part;
                    return c;
                }
                c.buttons.push_back(b);
            }
            if (plus == std::string::npos) break;
            start = plus + 1;
        }
        if (c.buttons.size() > 6) {
            c.error = "ボタンが多すぎます";
            return c;
        }
        c.valid = true;
        return c;
    }

    int Command::Priority() const {
        if (!valid) return -1;
        int score = 0;
        // 昇龍 (623 / 421) は波動・竜巻 (236 / 214) より先 (623 の入れ方は 236 も含むことが多いので)
        if (steps.size() == 3 && steps[0].kind == Kind::Dir && steps[1].kind == Kind::Dir && steps[2].kind == Kind::Dir) {
            const int a = steps[0].dir, b = steps[1].dir, c = steps[2].dir;
            if ((a == 6 && b == 2 && c == 3) || (a == 4 && b == 2 && c == 1)) score += 50;
        }
        for (const Step& s : steps) {
            if (s.kind == Kind::Rotation) score += 1000;
            else if (s.kind == Kind::Charge) score += 500;
            else if (s.dir != 5) score += steps.size() == 1 ? 10 : 100;
        }
        return score + static_cast<int>(buttons.size());
    }

    std::string Command::Describe() const {
        if (!valid) return error;
        std::string motion;
        for (const Step& s : steps) {
            if (s.kind == Kind::Rotation) motion += "360";
            else if (s.kind == Kind::Charge) motion += "[" + std::to_string(s.dir) + "]";
            else motion += std::to_string(s.dir);
        }
        std::string out;
        if (const char* name = MotionName(motion)) out = std::string(name) + " (" + motion + ")";
        else if (motion == "5") out = "通常技";
        else if (steps.size() == 1) out = "方向 " + motion;
        else out = motion;
        if (buttons.empty()) {
            // 移動の技
            if (motion == "2") return "しゃがみ (下を入れている間)";
            if (motion == "6") return "前歩き (入れている間)";
            if (motion == "4") return "後ろ歩き (入れている間)";
            if (motion == "8") return "垂直ジャンプ";
            if (motion == "9") return "前ジャンプ";
            if (motion == "7") return "後ろジャンプ";
            return out + " (ボタンなし。最後の向きを入れた瞬間)";
        }
        out += " + ";
        for (size_t i = 0; i < buttons.size(); ++i) {
            if (i > 0) out += " + ";
            const uint32_t b = buttons[i];
            if (b == kPunches) out += "パンチ";
            else if (b == kKicks) out += "キック";
            else if (b == kLP) out += "弱P";
            else if (b == kMP) out += "中P";
            else if (b == kHP) out += "強P";
            else if (b == kLK) out += "弱K";
            else if (b == kMK) out += "中K";
            else if (b == kHK) out += "強K";
        }
        return out;
    }

    // ================================================================
    // 履歴と判定
    // ================================================================
    void InputHistory::Push(const InputFrame& frame) {
        frames_.push_back(frame);
        if (frames_.size() > kMax) frames_.erase(frames_.begin(), frames_.begin() + static_cast<long long>(frames_.size() - kMax));
    }

    int FacingDir(int dir, bool facingRight) {
        if (facingRight) return dir;
        switch (dir) {
        case 1: return 3; case 3: return 1;
        case 4: return 6; case 6: return 4;
        case 7: return 9; case 9: return 7;
        default: return dir;
        }
    }

    bool MatchCommand(const Command& command, const InputHistory& history, bool facingRight, const InputSettings& settings) {
        if (!command.valid) return false;
        const std::vector<InputFrame>& f = history.Frames();
        const bool noButton = command.buttons.empty();     // 移動の技 : 向きだけ
        if (f.empty() || (!noButton && !ButtonsMatch(command.buttons, f))) return false;
        const int n = static_cast<int>(f.size());
        const int tb = n - 1;
        auto dirAt = [&](int t) { return FacingDir(f[t].dir, facingRight); };

        const std::vector<Command::Step>& steps = command.steps;
        // 通常技 : ボタンを押したときの向き
        if (steps.size() == 1 && steps[0].kind == Command::Kind::Dir) {
            const int d = steps[0].dir;
            const int now = dirAt(tb);
            if (d == 5) return true;
            if (d == 2) return now == 1 || now == 2 || now == 3;
            return now == d;
        }
        // 1 回転 : 前・下・後ろ・上を全部通る
        if (steps.size() == 1 && steps[0].kind == Command::Kind::Rotation) {
            bool right = false, down = false, left = false, up = false;
            for (int t = std::max(0, tb - settings.motionFrames * 2); t <= tb; ++t) {
                const int d = dirAt(t);
                right |= InSet(d, 6);
                down |= InSet(d, 2);
                left |= InSet(d, 4);
                up |= InSet(d, 8);
            }
            return right && down && left && up;
        }
        // 方向を順に (後ろから探す。間に別の向きが入ってもよい)
        const int earliest = std::max(0, tb - settings.motionFrames);
        int t = tb;
        int nextFound = -1;     // 1 つ後ろの向きが見つかったフレーム (溜めの判定に使う)
        for (int s = static_cast<int>(steps.size()) - 1; s >= 0; --s) {
            const Command::Step& step = steps[s];
            if (step.kind == Command::Kind::Dir) {
                // 最後の向き : ボタンの技は buttonBuffer の中、ボタンなしの技は「今入れた」とき
                const int limit = (s == static_cast<int>(steps.size()) - 1) ? (noButton ? tb : std::max(0, tb - settings.buttonBuffer)) : earliest;
                int found = -1;
                for (int u = t; u >= earliest; --u) {
                    if (dirAt(u) == step.dir) { found = u; break; }
                }
                if (found < 0) return false;
                // その向きを入れ始めたフレームまで戻る (押しっぱなしの間は「入れた」に数えない)
                while (found - 1 >= 0 && dirAt(found - 1) == step.dir) --found;
                if (found < limit) return false;
                nextFound = found;
                t = found - 1;
                if (t < 0 && s > 0) return false;
            } else if (step.kind == Command::Kind::Charge) {
                // 次の向きの少し前まで、chargeFrames 以上続けて溜めの向きに入れていた
                bool charged = false;
                for (int end = nextFound - 1; end >= std::max(0, nextFound - kChargeGrace) && !charged; --end) {
                    if (!InSet(dirAt(end), step.dir)) continue;
                    int run = 0;
                    for (int u = end; u >= 0 && InSet(dirAt(u), step.dir); --u) ++run;
                    charged = run >= settings.chargeFrames;
                }
                if (!charged) return false;
            } else {
                return false;
            }
        }
        return true;
    }

    int FindCommand(const Character& character, const InputHistory& history, bool facingRight, bool airborne) {
        // 1 回目 : ボタンのある技 (攻撃)。2 回目 : ボタンなしの技 (移動。攻撃が無いときだけ)
        for (int pass = 0; pass < 2; ++pass) {
            int best = -1;
            int bestPriority = -1;
            for (int i = 0; i < static_cast<int>(character.actions.size()); ++i) {
                const Action& a = character.actions[i];
                if (a.command.empty()) continue;
                if ((a.stance == Stance::Air) != airborne) continue;   // 地上の技と空中の技を分ける (立ち・しゃがみは向きで分ける)
                const Command c = ParseCommand(a.command);
                if (!c.valid || c.buttons.empty() != (pass == 1)) continue;
                const int priority = c.Priority();
                if (priority <= bestPriority) continue;
                if (MatchCommand(c, history, facingRight, character.input)) {
                    best = i;
                    bestPriority = priority;
                }
            }
            if (best >= 0) return best;
        }
        return -1;
    }

} // namespace EGGEngine::Fight
