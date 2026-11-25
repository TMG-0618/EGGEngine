#include "FightMotion.h"

#include <algorithm>
#include <cmath>

namespace EGGEngine::Fight {

    namespace {
        constexpr float kFrameTime = 1.0f / 60.0f;

        // 今のフレームの、キャラの空間 (位置 0・右向き) のポーズ
        void SolveLocal(const Character& c, const FighterState& s, PoseResult& result) {
            const Action& a = c.actions[s.action];
            const Pose pose = a.keys.empty() ? ToPose(c.stance) : EvaluatePose(a, c.rig, static_cast<float>(s.frame));
            SolvePose(c.rig, pose, result);
        }

        // ワールドの四角 (左向きなら X を反転)
        Rect ToWorld(const Rect& local, const FighterState& s) {
            Rect r = local;
            r.x = s.position.x + (s.facingRight ? local.x : -local.x);
            r.y = s.position.y + local.y;
            return r;
        }

        bool Overlap(const Rect& a, const Rect& b) {
            return std::abs(a.x - b.x) * 2.0f < a.w + b.w && std::abs(a.y - b.y) * 2.0f < a.h + b.h;
        }
    }

    int FindAction(const Character& character, const std::string& name) {
        for (int i = 0; i < static_cast<int>(character.actions.size()); ++i) {
            if (character.actions[i].name == name) return i;
        }
        return -1;
    }

    int IdleActionIndex(const Character& character) {
        const int idle = FindAction(character, "Idle");
        if (idle >= 0) return idle;
        for (int i = 0; i < static_cast<int>(character.actions.size()); ++i) {
            if (character.actions[i].loop && character.actions[i].stance != Stance::Air) return i;
        }
        return character.actions.empty() ? -1 : 0;
    }

    void StartAction(const Character& character, FighterState& state, int action) {
        if (action < 0 || action >= static_cast<int>(character.actions.size())) return;
        const Action& a = character.actions[action];
        state.action = action;
        state.frame = 0;
        state.finished = false;
        if (!a.inheritMotion) {
            // 自分の動きを持つ技 : 止まってから、移動キーで動く。空中なら重力で落ちる (移動キーで変えられる)
            state.velocity = Vector3();
            state.gravity = state.airborne;
            state.holdKey = -1;
        } else {
            // ジャンプ攻撃 : 速さ・重力はそのまま
            state.holdKey = -1;
            state.gravity = state.airborne || state.gravity;
        }
    }

    void StepFighter(const Character& character, FighterState& state) {
        state.landed = false;
        if (state.action < 0 || state.action >= static_cast<int>(character.actions.size())) return;
        const Action& a = character.actions[state.action];

        // 1. 移動キー
        if (!a.inheritMotion && !state.finished) {
            for (int i = 0; i < static_cast<int>(a.moves.size()); ++i) {
                const MoveKey& m = a.moves[i];
                if (m.frame != state.frame) continue;
                state.velocity = Vector3(m.vx, m.vy, 0.0f);
                state.holdKey = m.hold ? i : -1;
                state.gravity = m.hold ? false : m.gravity;
            }
            if (state.holdKey >= 0 && state.holdKey < static_cast<int>(a.moves.size())) {
                const MoveKey& m = a.moves[state.holdKey];
                state.velocity = Vector3(m.vx, m.vy, 0.0f);
            }
        }
        // 2. 重力
        if (state.holdKey < 0 && (state.gravity || state.airborne)) {
            state.velocity.y -= character.gravity * kFrameTime;
        }
        // 3. 動かす
        state.position.x += state.velocity.x * kFrameTime * (state.facingRight ? 1.0f : -1.0f);
        state.position.y += state.velocity.y * kFrameTime;

        // 4. 地面
        if (state.position.y > 1.0e-4f) {
            state.airborne = true;
        } else {
            state.position.y = 0.0f;
            if (state.airborne && state.velocity.y <= 0.0f) {
                // 着地 : landAction の技へ (空 = Land、無ければ Idle)
                state.airborne = false;
                state.velocity = Vector3();
                state.gravity = false;
                state.holdKey = -1;
                state.landed = true;
                int next = FindAction(character, a.landAction.empty() ? std::string("Land") : a.landAction);
                if (next < 0) next = IdleActionIndex(character);
                StartAction(character, state, next);
                return;
            }
            if (state.velocity.y < 0.0f) state.velocity.y = 0.0f;
            state.airborne = false;
        }

        // 5. フレーム
        if (state.finished) return;
        if (state.frame + 1 < a.frames) {
            ++state.frame;
        } else if (a.loop) {
            state.frame = 0;
            state.holdKey = -1;
        } else if (state.airborne) {
            state.finished = true;      // 着地まで最後のポーズのまま (後隙)
        } else {
            StartAction(character, state, IdleActionIndex(character));
        }
    }

    void SolveFighter(const Character& character, const FighterState& state, Pose& pose, PoseResult& result) {
        const Action& a = character.actions[state.action];
        pose = a.keys.empty() ? ToPose(character.stance) : EvaluatePose(a, character.rig, static_cast<float>(state.frame));
        OffsetPose(pose, state.position);
        SolvePose(character.rig, pose, result);
    }

    int AddMovementActions(Character& c) {
        int added = 0;
        const PoseKey base = c.stance;
        // 構えから変えたポーズ (つながらないキー)
        auto pose = [&](int frame, Ease ease, float rootY, float fistY, const Vector3& torso) {
            PoseKey k = base;
            k.useStance = false;
            k.frame = frame;
            k.ease = ease;
            k.root.y += rootY;
            k.limbs[ArmL].target.y += fistY;
            k.limbs[ArmR].target.y += fistY;
            k.torso = k.torso + torso;
            return k;
        };
        auto linked = [&](int frame, Ease ease) {
            PoseKey k;
            k.frame = frame;
            k.ease = ease;
            CopyStance(base, k);
            return k;
        };
        // 足を体の下に引きつけた空中のポーズ
        auto tuck = [&](int frame) {
            PoseKey k = pose(frame, Ease::Smooth, 0.0f, 0.04f, Vector3());
            k.limbs[LegL].target = Vector3(0.18f, 0.42f, 0.02f);
            k.limbs[LegR].target = Vector3(-0.12f, 0.36f, 0.04f);
            return k;
        };
        auto add = [&](const std::string& name, const std::string& command, Stance stance, int frames, bool loop) -> Action* {
            if (FindAction(c, name) >= 0) return nullptr;
            Action a = MakeDefaultAction(c, name, frames, loop);
            a.command = command;
            a.stance = stance;
            a.keys.clear();
            c.actions.push_back(a);
            ++added;
            return &c.actions.back();
        };

        // しゃがみ : 下を入れている間
        if (Action* a = add("Crouch", "2", Stance::Crouch, 30, true)) {
            a->keys.push_back(pose(0, Ease::Smooth, -0.38f, -0.34f, Vector3(0.0f, 0.0f, -6.0f)));
            for (HitBox& b : a->boxes) {
                if (b.kind == BoxKind::Hurt && b.bone < 0) { b.y = 0.3f; b.h = 0.6f; }     // 脚の分を低く
                if (b.kind == BoxKind::Push) { b.y = 0.55f; b.h = 1.1f; }
            }
        }
        // 歩き : 入れている間、一定の速さ
        if (Action* a = add("WalkF", "6", Stance::Stand, 30, true)) {
            a->keys.push_back(linked(0, Ease::Smooth));
            a->moves.push_back(MoveKey{ 0, 1.6f, 0.0f, true, false });
        }
        if (Action* a = add("WalkB", "4", Stance::Stand, 30, true)) {
            a->keys.push_back(linked(0, Ease::Smooth));
            a->moves.push_back(MoveKey{ 0, -1.3f, 0.0f, true, false });
        }
        // ジャンプ : 4 フレームしゃがんでから踏み切る。高さ = vy² / 2g (6.9 m/秒 → 約 1.3 m、滞空 約 45 フレーム)
        const float jumpUp = 6.9f;
        struct JumpDef { const char* name; const char* command; float vx; };
        const JumpDef jumps[3] = { { "Jump", "8", 0.0f }, { "JumpF", "9", 2.6f }, { "JumpB", "7", -2.4f } };
        for (const JumpDef& j : jumps) {
            if (Action* a = add(j.name, j.command, Stance::Stand, 40, false)) {
                a->keys.push_back(linked(0, Ease::Linear));
                a->keys.push_back(pose(3, Ease::Smooth, -0.12f, -0.05f, Vector3()));
                a->keys.push_back(tuck(10));
                a->moves.push_back(MoveKey{ 4, j.vx, jumpUp, false, true });
                for (HitBox& b : a->boxes) b.end = a->frames - 1;
            }
        }
        // 着地 : 4 フレームの硬直
        if (Action* a = add("Land", "", Stance::Stand, 4, false)) {
            a->keys.push_back(pose(0, Ease::Smooth, -0.12f, -0.05f, Vector3()));
            a->keys.push_back(linked(3, Ease::Linear));
        }
        // ダッシュ : 12 フレーム前へ、6 フレームで止まる
        if (Action* a = add("Dash", "66", Stance::Stand, 18, false)) {
            a->keys.push_back(linked(0, Ease::Smooth));
            a->keys.push_back(pose(4, Ease::Smooth, -0.05f, 0.0f, Vector3(0.0f, 0.0f, -12.0f)));
            a->keys.push_back(linked(17, Ease::Linear));
            a->moves.push_back(MoveKey{ 0, 6.0f, 0.0f, true, false });
            a->moves.push_back(MoveKey{ 12, 0.0f, 0.0f, true, false });
        }
        // バックステップ : 後ろへ小さく跳ぶ (空中に出るので、着地で Land へ)
        if (Action* a = add("Backstep", "44", Stance::Stand, 20, false)) {
            a->keys.push_back(linked(0, Ease::Smooth));
            a->keys.push_back(pose(3, Ease::Smooth, 0.0f, 0.02f, Vector3(0.0f, 0.0f, 10.0f)));
            a->moves.push_back(MoveKey{ 0, -5.5f, 3.0f, false, true });
        }
        return added;
    }

    bool IsInvulnerable(const Action& action, int frame, uint32_t flags) {
        for (const Invuln& v : action.invuln) {
            if (frame >= v.start && frame <= v.end && (v.flags & flags) == flags) return true;
        }
        return false;
    }

    bool IsAttacking(const Action& action, int frame) {
        int last = -1;
        for (const HitBox& b : action.boxes) {
            if (b.kind == BoxKind::Attack || b.kind == BoxKind::Throw) last = std::max(last, b.end);
        }
        return last >= 0 && frame <= last;
    }

    HitResult CheckHit(const Character& attacker, const FighterState& as, const Character& defender, const FighterState& ds) {
        HitResult result;
        if (as.action < 0 || ds.action < 0) return result;
        const Action& aa = attacker.actions[as.action];
        const Action& da = defender.actions[ds.action];
        if (as.finished) return result;
        PoseResult ap, dp;
        SolveLocal(attacker, as, ap);
        SolveLocal(defender, ds, dp);

        for (int i = 0; i < static_cast<int>(aa.boxes.size()); ++i) {
            const HitBox& attack = aa.boxes[i];
            if (!IsBoxActive(attack, as.frame)) continue;
            const bool isThrow = attack.kind == BoxKind::Throw;
            if (attack.kind != BoxKind::Attack && !isThrow) continue;
            // 投げ : 地上の投げは地上の相手、空中投げは空中の相手
            if (isThrow && as.airborne != ds.airborne) continue;
            const Rect ar = ToWorld(EvaluateBox(attack, attacker.rig, ap), as);
            bool touched = false;
            for (const HitBox& hurt : da.boxes) {
                if (hurt.kind != BoxKind::Hurt || !IsBoxActive(hurt, ds.frame)) continue;
                if (Overlap(ar, ToWorld(EvaluateBox(hurt, defender.rig, dp), ds))) { touched = true; break; }
            }
            if (!touched) continue;
            // 無敵
            uint32_t need = isThrow ? kInvulnThrow : kInvulnStrike;
            const bool air = as.airborne;
            if (IsInvulnerable(da, ds.frame, need) || (air && !isThrow && IsInvulnerable(da, ds.frame, kInvulnAir))) {
                result.blockedByInvuln = true;
                continue;
            }
            result.hit = true;
            result.isThrow = isThrow;
            result.airAttack = air;
            result.box = i;
            result.counter = !isThrow && IsAttacking(da, ds.frame);
            return result;
        }
        return result;
    }

} // namespace EGGEngine::Fight
