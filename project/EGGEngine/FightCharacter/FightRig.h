#pragma once
// ============================================================
// FightRig : 格ゲーのキャラクターのデータと計算 (箱の人形・ポーズのキー・2D の当たり判定)
//
//   エディタ (CharacterEditorWindow) とゲームの両方で使えるように、描画や ImGui には依存しない。
//
//   ■座標 : キャラの足元が原点。+X が前 (キャラの向き)、+Y が上、Z が奥行き (キャラの左が +Z、右が -Z)。
//          当たり判定は Z = 0 の面 (横から見た X-Y) の四角 (2D)
//
//   ■人形 (Rig) : 14 個の部位を、プリミティブの立方体を伸ばした箱で作る
//       胴 ─ 頭
//          ├ 上腕 L/R ─ 前腕 ─ 拳
//          └ もも L/R ─ すね ─ 足
//     ・どの部位も「親につながる関節」が回転の中心 (pivot)。腕・脚は下 (-Y)、胴・頭は上 (+Y) へ伸びる
//     ・関節のつなぎ方
//         B (面を共有) : ひじ・手首・ひざ。親の箱の先の面 = 子の箱の根元の面 にして、
//                        その面を 2 つの部位の向きのちょうど中間 (Slerp 0.5) に置く → 曲げても継ぎ目が開かない
//         A (玉で埋める) : 首・肩・股関節・足首。3 軸で回る所は、関節に球を置いて隙間を埋める
//
//   ■ポーズ (PoseKey) : フレームごとのキー
//     ・root : キャラ全体の位置のずれ (踏み込み・しゃがみ・ジャンプ)
//     ・torso / head : 胴・頭の回転 (度。FK)
//     ・limbs : 腕と脚は IK。手首 / 足首の目標の位置 (キャラの空間) と、ひじ・ひざの向き (swivel、度)、
//               拳の回転 / 足の向き (度) を持つ。IK は 2 本の骨を余弦定理で 1 回で解く (反復しないので震えない・必ず同じ答え)
//     ・基本の構え (Character::stance) : キャラごとの構え。useStance のキーは構えにつながっていて、
//       構えを変えると Idle や技の始め・終わりのキーが全部一緒に変わる (キャラの中で構えを統一する)
//     ・キーの間は補間 (Step / Linear / Smooth)。目標の位置を補間してから IK を解くので、パンチの拳はまっすぐ進む
//
//   ■動き (FightMotion.h) : 移動キー (速さ)・重力・着地。ジャンプ攻撃は inheritMotion でジャンプの軌道のまま、
//     空中必殺技は自分の移動キーを持ち、着地したら landAction へ。空中の技は終わっても着地まで最後のポーズのまま (後隙)
//   ■無敵 (Invuln) : 打撃・投げ・空中攻撃 (対空無敵)。空中攻撃かどうかは、当たったときに攻撃した側が空中にいるかで決まる
//
//   ■当たり判定 (HitBox) : 2D の四角。種類 (やられ / 攻撃 / 押し合い / 投げ)、出ているフレームの範囲、
//     bone を選ぶと、その部位の中心について動く (拳に付けた攻撃判定は、拳と一緒に動く)
//
//   ■ファイル : resources/Characters/<名前>.fchar.json (version 2)。数字は 3 桁に丸め、短い物は 1 行にまとめて書く
// ============================================================
#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Quaternion/Quaternion.h"
#include "EGGEngine/FightCharacter/FightCommand.h"

namespace EGGEngine::Fight {

    // ---------------- 部位 ----------------
    enum Part : int {
        Torso, Head,
        UpperArmL, ForearmL, FistL,
        UpperArmR, ForearmR, FistR,
        ThighL, ShinL, FootL,
        ThighR, ShinR, FootR,
        kPartCount
    };
    enum Limb : int { ArmL, ArmR, LegL, LegR, kLimbCount };

    struct PartInfo {
        const char* id;         // JSON の名前
        const char* label;      // 画面に出す名前
        int parent;             // 親の部位 (-1 = 足元の原点)
        bool chained;           // 親と面を共有してつなぐ (B)。false の関節には球を置く (A)
        float dir;              // 伸びる向き (+1 = 上、-1 = 下)
        int limb;               // どの腕・脚か (-1 = 胴・頭)
    };
    const PartInfo& GetPartInfo(int part);

    struct LimbInfo {
        const char* id;
        const char* label;
        int upper, lower, end;  // 上腕 / もも、前腕 / すね、拳 / 足
    };
    const LimbInfo& GetLimbInfo(int limb);

    // ---------------- 人形の寸法 ----------------
    struct RigPart {
        Vector3 joint;          // 関節の位置 (親のローカル)。前腕・拳・すね・足は親の長さから決まる (値は使わない)
        float length = 0.3f;    // 長さ (Y)
        float width = 0.1f;     // 幅 (Z)
        float depth = 0.1f;     // 奥行き (X)
        float forward = 0.0f;   // 箱を前 (X) へずらす (足のつま先)
    };
    struct Rig {
        std::array<RigPart, kPartCount> parts;
        static Rig Default();
        // 関節の位置 (親のローカル)。つながった部位は親の先の位置
        Vector3 JointOf(int part) const;
        // 関節に置く球の半径 (A の関節)
        float BallRadius(int part) const;
    };

    // ---------------- ポーズ ----------------
    enum class Ease : int { Step, Linear, Smooth };

    struct LimbPose {
        Vector3 target;         // 手首 / 足首の目標 (キャラの空間)
        float swivel = 0.0f;    // ひじ・ひざを、肩→手首の線のまわりに回す (度)
        Vector3 end;            // 拳の回転 (度。前腕に対して) / 足の向き (度。キャラの空間。ひざを曲げても地面に平ら)
    };
    struct PoseKey {
        int frame = 0;
        Ease ease = Ease::Linear;   // 次のキーまでの補間
        Vector3 root;               // 全体の位置のずれ
        Vector3 torso;              // 胴の回転 (度)
        Vector3 head;               // 頭の回転 (度。胴に対して)
        std::array<LimbPose, kLimbCount> limbs;
        bool useStance = false;     // キャラの基本の構えにつなぐ (構えを変えると、このキーも一緒に変わる)
    };

    // ---------------- 当たり判定 ----------------
    enum class BoxKind : int { Hurt, Attack, Push, Throw, kCount };
    const char* BoxKindId(BoxKind kind);
    const char* BoxKindLabel(BoxKind kind);

    struct HitBox {
        BoxKind kind = BoxKind::Hurt;
        float x = 0.0f, y = 1.0f;   // 中心 (bone があれば、その部位の中心からのずれ)
        float w = 0.4f, h = 0.4f;   // 大きさ
        int start = 0, end = 0;     // 出ているフレーム (両端を含む)
        int bone = -1;              // ついて動く部位 (-1 = キャラの位置について動く)
    };

    // ---------------- 動き ----------------
    // 移動キー : frame から効く速さ (m / 秒。vx は前 (相手の方) が +、vy は上が +)
    //   hold = true  : 次の移動キーまで、この速さを毎フレーム保つ (歩き・ダッシュ・急降下。重力は効かない)
    //   hold = false : このフレームに速さを入れるだけ (ジャンプの踏み切り)。その後は gravity なら重力で落ちる
    struct MoveKey {
        int frame = 0;
        float vx = 0.0f, vy = 0.0f;
        bool hold = true;
        bool gravity = false;   // このキーから重力を効かせる (hold = false のとき)
    };
    // 無敵 : start〜end フレームに、flags の種類の攻撃が当たらない
    enum InvulnFlag : uint32_t {
        kInvulnStrike = 1u << 0,    // 打撃 (地上・空中とも)
        kInvulnThrow = 1u << 1,     // 投げ
        kInvulnAir = 1u << 2,       // 空中攻撃 (対空無敵。相手が空中にいるときの攻撃が当たらない)
    };
    struct Invuln {
        int start = 0, end = 0;
        uint32_t flags = kInvulnAir;
    };

    // ---------------- 技 ----------------
    enum class Stance : int { Stand, Crouch, Air };
    const char* StanceId(Stance stance);
    const char* StanceLabel(Stance stance);

    struct Action {
        std::string name = "New";
        std::string command;        // テンキー表記 (例 : 5LP、236HP、2MK、[4]6P、360P)。書き方は FightCommand.h
        Stance stance = Stance::Stand;
        int frames = 30;            // 全体のフレーム数
        bool loop = false;
        int damage = 0;
        int hitstun = 0;            // 当てたときの相手の硬直
        int blockstun = 0;          // ガードさせたときの相手の硬直
        std::vector<PoseKey> keys;  // フレームの順
        std::vector<HitBox> boxes;
        // 動き
        bool inheritMotion = false; // 動きを引き継ぐ (ジャンプ攻撃 : ポーズだけで、座標はジャンプの軌道のまま)
        std::vector<MoveKey> moves; // 移動キー (inheritMotion なら使わない)
        std::string landAction;     // 空中で着地したら移る技 (空 = Land、無ければ Idle)。急降下の後隙はここに作る
        std::vector<Invuln> invuln; // 無敵
    };

    // ---------------- モデル (見た目) ----------------
    // エディタで作った動きを、ボーン付きのモデル (FBX) に写す設定。計算は FightRetarget.h
    struct ModelBinding {
        std::string path;           // モデルのファイル (例 : resources/Characters/Hero.fbx)。空 = 箱の人形のまま
        float yaw = 0.0f;           // モデルの前を +X (相手の方) に向ける回転 (度、Y 軸まわり)
        float scale = 1.0f;         // モデルの大きさの倍率
        bool fitIK = true;          // 手首・足首を、モデルの腕・脚の長さで IK を解き直して合わせる
        std::array<std::string, kPartCount> bones;  // 部位ごとのボーンの名前 (空 = 使わない。親について動く)
    };

    struct Character {
        std::string name = "NewCharacter";
        Rig rig = Rig::Default();
        InputSettings input;        // コマンドの入力の猶予 (溜め・方向・ボタン)
        ModelBinding model;         // 見た目のモデル
        float gravity = 18.5f;      // 重力 (m / 秒²)。ジャンプの高さ・滞空の基準
        PoseKey stance;             // 基本の構え (Idle や技の始め・終わりのキーをこれにつなぐ)。MakeDefaultCharacter / 読み込みで決まる
        std::vector<Action> actions;
    };

    // ---------------- 計算 ----------------
    // 補間した後のポーズ (回転はクォータニオン)
    struct Pose {
        Vector3 root;
        Quaternion torso, head;
        struct Limb { Vector3 target; float swivel = 0.0f; Quaternion end; };
        std::array<Limb, kLimbCount> limbs;
    };
    struct Transform {
        Vector3 position;       // 関節 (pivot) の位置
        Quaternion rotation;    // 向き
    };
    struct PoseResult {
        std::array<Transform, kPartCount> parts;
        std::array<bool, kLimbCount> reached{};     // IK が目標に届いたか (遠すぎると伸ばしきって止まる)
    };

    // 新しいキャラの構え
    PoseKey DefaultPose(const Rig& rig);
    Pose ToPose(const PoseKey& key);
    PoseKey ToKey(const Pose& pose, int frame, Ease ease);
    // frame (小数も可) のポーズ。キーが無ければ構え
    Pose EvaluatePose(const Action& action, const Rig& rig, float frame);
    // IK を解いて、全部の部位の位置と向きを決める
    void SolvePose(const Rig& rig, const Pose& pose, PoseResult& out);
    // 2 本の骨の IK (root から target へ。pole はひじ・ひざを向けたい向き)。届いたら true
    //   upperRot / lowerRot : 骨の向き (骨はローカルの -Y へ伸び、ひじ・ひざはローカルの Z 軸 (幅の向き) まわりに曲がる)
    //   flipHinge : 曲がる軸を逆にする (ひじは後ろ、ひざは前を pole にするので、腕は true にして軸の向きをそろえる)
    bool SolveTwoBone(const Vector3& root, const Vector3& target, float upperLength, float lowerLength,
        const Vector3& pole, Quaternion& upperRot, Quaternion& lowerRot, Vector3& elbow, bool flipHinge = false);

    // 部位の箱の中心 (キャラの空間)
    Vector3 PartCenter(const Rig& rig, const PoseResult& pose, int part);

    // 人形の形 (B + A)。corners[0..3] が根元の面、[4..7] が先の面 (どちらも同じ回り順)
    struct BodyMesh {
        struct Box {
            int part = 0;
            std::array<Vector3, 8> corners;
            bool capBase = true;    // 根元の面を描くか (親と共有している面は描かない)
            bool capTip = true;     // 先の面を描くか
            Vector3 center;
        };
        struct Ball { int part = 0; Vector3 center; float radius = 0.05f; };
        std::vector<Box> boxes;
        std::vector<Ball> balls;
    };
    void BuildBodyMesh(const Rig& rig, const PoseResult& pose, BodyMesh& out);

    // 当たり判定
    struct Rect { float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f; };     // 中心と大きさ
    inline bool IsBoxActive(const HitBox& box, int frame) { return frame >= box.start && frame <= box.end; }
    Rect EvaluateBox(const HitBox& box, const Rig& rig, const PoseResult& pose);
    // origin : キャラの位置 (bone の無い四角を動かす。bone のある四角は pose がもう動いている)
    Rect EvaluateBox(const HitBox& box, const Rig& rig, const PoseResult& pose, const Vector3& origin);
    // ポーズ全体を動かす (root と、手首・足首の目標)
    void OffsetPose(Pose& pose, const Vector3& offset);

    // フレームデータ (攻撃判定から出す)。攻撃判定が無ければ startup = 0
    struct FrameData { int startup = 0, active = 0, recovery = 0; };
    FrameData ComputeFrameData(const Action& action);

    // キー
    int FindKey(const Action& action, int frame);   // そのフレームのキーの番号 (-1 = 無い)
    void SortKeys(Action& action);

    // ---------------- ファイル ----------------
    // 基本の構え : useStance のキーに構えの値を写す (構えを変えたら呼ぶ)。写したキーの数を返す
    int ApplyStance(Character& character);
    // キーを構えの値にする (frame・ease はそのまま)
    void CopyStance(const PoseKey& stance, PoseKey& key);

    // 新しい技 : 始め (と、ループしない技は終わり) のキーを基本の構えにつなぐ
    Action MakeDefaultAction(const Character& character, const std::string& name, int frames, bool loop);
    Character MakeDefaultCharacter(const std::string& name);
    std::string ToJson(const Character& character);
    bool FromJson(const std::string& text, Character& character, std::string& error);
    bool SaveFile(const std::filesystem::path& path, const Character& character, std::string& error);
    bool LoadFile(const std::filesystem::path& path, Character& character, std::string& error);

} // namespace EGGEngine::Fight
