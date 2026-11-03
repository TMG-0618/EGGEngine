#include "Assets/NativeComponents/HunterPlayerController.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "EGGEngine/Component/JointComponent.h"
#include "EGGEngine/Component/ParticleComponents.h"
#include "Assets/NativeComponents/DamagePopup.h"
#include "Assets/NativeComponents/HitEffect.h"

namespace EGGEngine {

    using Hunter::BladeKey;
    using Hunter::Command;
    using Hunter::Hitbox;
    using Hunter::Move;
    using Hunter::MoveData;
    using Pose = HunterPlayerController::Pose;

    namespace {
        constexpr float kPi = 3.14159265358979f;

        // ---- 体の寸法 (モデルの単位。シーンの組み方と合わせる) ----
        constexpr float kUpperArm = 1.12f, kForearm = 1.26f;   // 肩→ひじ、ひじ→手の中心
        constexpr float kThigh = 1.45f, kShin = 1.45f;         // 腰→ひざ、ひざ→足首
        const Vector3 kSoleFromAnkle{ 0.0f, -0.16f, -0.12f };   // 足首から足の裏の中心 (足が水平のとき)
        // ---- 刀 (MonkeyHunterWeponLong.obj を 1.15 倍。SwordPivot から見た位置) ----
        //   持ち手 : つば (0.52) 〜 柄の端 (-1.88)。長さ約 2.4 = 腕の長さ。刃 : つば 〜 切っ先 (5.37)。長さ約 4.8
        const Vector3 kGripTop{ 0.0f, 0.30f, 0.0f };            // 右手 : つばのすぐ下 (刃に近い所)
        const Vector3 kGripBottom{ 0.0f, -1.55f, 0.0f };        // 左手 : 柄の端より少し内側
        constexpr float kHandMid = (0.30f - 1.55f) * 0.5f;      // 両手の真ん中
        constexpr float kPommel = -1.88f;                       // 柄の端
        constexpr float kBladeTip = 5.37f;                      // 切っ先
        // ---- 刀が入ってはいけない体の範囲 (胴体の空間) ----
        constexpr float kTorsoRadius = 0.82f;                   // 胴体の筒 (半径 0.7) + 柄の太さ
        constexpr float kTorsoBottom = -0.15f, kTorsoTop = 2.7f;
        const Vector3 kHeadCenter{ 0.0f, 3.36f, 0.0f };
        constexpr float kHeadRadius = 0.8f;
        constexpr float kLeftHandClear = 1.1f;                  // 左手と胴体の中心の距離の下限
        // 両手の真ん中の位置 (胴体の空間。-X がキャラの右)。刀の向き (角度) ごとに 10 度おきに決めてある。
        //   手はなるべく体の正面 (X = 0) で持つ。柄 (長さ約 2.4) を両手で広く持つので、刀が前〜斜め下を向く間は
        //   AutoSweep で刀を右へ倒し、柄の端が体の左脇を抜けるようにする。
        //   sweep 15 (+ AutoSweep) で次を満たし、隣の角度となめらかにつながる位置を計算で選んだ。
        //     ・柄が胴体・頭に入らない、切っ先・柄の端が地面に刺さらない
        //     ・左手は左肩から 1.5 以上、胴体の中心から 1.1 以上離す (左腕が折りたたまれて胴体に入らないように)
        //     ・両腕が届く (2.3 以内)
        //   真下を向く 190 度だけは長い刀を地面に刺さないことを優先して、左手の条件を外している。
        //   ほかの傾きのときは KeepSwordClear が押し出して直す
        struct GripKey { float angle; Vector3 position; };
        const GripKey kGripKeys[] = {
            {   0.0f, {  0.00f,  2.90f, -1.30f } },
            {  10.0f, {  0.00f,  2.70f, -1.40f } },
            {  20.0f, {  0.10f,  2.40f, -1.50f } },
            {  30.0f, {  0.60f,  1.60f, -1.40f } },
            {  40.0f, {  0.60f,  1.60f, -1.40f } },
            {  50.0f, {  0.00f,  1.90f, -1.70f } },
            {  60.0f, {  0.00f,  1.90f, -1.70f } },
            {  70.0f, {  0.00f,  1.90f, -1.70f } },
            {  80.0f, {  0.00f,  1.80f, -1.80f } },
            {  90.0f, {  0.00f,  1.80f, -1.80f } },
            { 100.0f, {  0.00f,  1.80f, -1.80f } },
            { 110.0f, {  0.00f,  1.80f, -1.80f } },
            { 120.0f, {  0.00f,  1.80f, -1.80f } },
            { 130.0f, {  0.00f,  2.00f, -1.70f } },
            { 140.0f, {  0.00f,  2.00f, -1.70f } },
            { 150.0f, {  0.00f,  2.60f, -1.40f } },
            { 160.0f, {  0.10f,  3.10f, -1.10f } },
            { 170.0f, {  0.40f,  3.40f, -0.90f } },
            { 180.0f, {  0.80f,  3.40f, -0.80f } },
            { 190.0f, {  0.70f,  3.40f, -0.70f } },
            { 200.0f, {  0.70f,  3.10f, -1.10f } },
            { 210.0f, {  0.60f,  2.80f, -1.30f } },
            { 220.0f, {  0.70f,  2.70f, -1.30f } },
            { 230.0f, {  0.80f,  2.60f, -1.30f } },
            { 240.0f, {  0.80f,  2.60f, -1.30f } },
            { 250.0f, {  0.80f,  2.60f, -1.30f } },
            { 260.0f, {  0.80f,  2.60f, -1.30f } },
            { 270.0f, {  0.50f,  3.00f, -1.10f } },
            { 280.0f, {  0.50f,  3.00f, -1.20f } },
            { 290.0f, {  0.50f,  3.00f, -1.20f } },
            { 300.0f, {  0.40f,  3.00f, -1.30f } },
            { 310.0f, {  0.10f,  3.00f, -1.40f } },
            { 320.0f, {  0.00f,  3.00f, -1.30f } },
            { 330.0f, {  0.00f,  3.00f, -1.20f } },
            { 340.0f, {  0.00f,  3.00f, -1.20f } },
            { 350.0f, {  0.00f,  3.00f, -1.20f } },
            { 360.0f, {  0.00f,  2.90f, -1.30f } },
        };

        // 刀が前〜斜め下 (30 〜 170 度) を向く間は、右へ自動で倒す (最大 55 度)。
        // 正面で持っても柄の端と左手が胴体から離れ、左腕が胴体に入らないように
        float AutoSweep(float swordAngle) {
            float a = std::fmod(swordAngle, 360.0f);
            if (a < 0.0f) a += 360.0f;
            auto smooth = [](float t) { t = (std::clamp)(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
            return 55.0f * smooth((a - 30.0f) / 40.0f) * (1.0f - smooth((a - 130.0f) / 40.0f));
        }

        // ---- 前転 ----
        // 丸まった体の中心 (地面の空間) と、前後・上下の半分の大きさ。回すときは一番下が地面に付くように中心を上下させる
        constexpr float kRollCenterY = 1.73f, kRollCenterZ = -1.89f;
        constexpr float kRollHalfLength = 2.15f, kRollHalfHeight = 1.18f;
        constexpr float kRollInvincibleStart = 0.04f;   // 無敵時間 (rollDuration に対する割合ではなく、0.62 秒のときの秒数)
        constexpr float kRollInvincibleEnd = 0.36f;
        constexpr float kRollCancel = 0.46f;            // 後半から次の行動へ
        constexpr float kRollBase = 0.62f;              // 下の時間の基準 (rollDuration で伸び縮み)

        // 縦斬り (1 回目・2 回目) か
        bool IsVerticalSlash(Move move) { return move == Move::Vertical1 || move == Move::Vertical2; }
        // 縦斬りの踏み込みを始める時間 (= 入力を見る時間) : 右肩の後ろで担いで振りかぶるところ。そこから振り切りまでで進む
        float VerticalStepStart(const MoveData& data) { return data.stepStart - 0.10f; }

        constexpr float kBlendTime = 0.08f;             // 技の出だしで、前の姿勢から滑らかにつなぐ時間
        constexpr float kHelmBranchDelay = 0.06f;       // 突進突きが当たってから飛び上がるまで
        const Vector4 kGaugeColor{ 0.55f, 0.80f, 1.00f, 1.0f };
        const Vector4 kGaugeReadyColor{ 1.00f, 0.82f, 0.20f, 1.0f };    // 2/3 以上 (強化できる)
        const Vector4 kStaminaColor{ 0.95f, 0.85f, 0.25f, 1.0f };
        const Vector4 kStaminaLowColor{ 0.95f, 0.35f, 0.20f, 1.0f };    // ローリング 1 回分に足りない

        const Vector4 kSpiritGaugeColor{ 0.62f, 0.62f, 0.66f, 1.0f };     // 画像のゲージ : 2/3 に届くまでは少し暗く
        const Vector4 kSpiritGaugeReadyColor{ 1.0f, 1.0f, 1.0f, 1.0f };   // 強化できる : 画像の色そのまま (赤く光る)
        const Vector4 kStaminaGaugeColor{ 1.0f, 1.0f, 1.0f, 1.0f };       // 画像のゲージ (UIGauge) のとき : 画像の色そのまま
        const Vector4 kStaminaGaugeLowColor{ 1.0f, 0.45f, 0.35f, 1.0f };

        // ---- 回復薬を飲む動き (drinkDuration が 2 秒のときの秒数。drinkDuration で伸び縮み) ----
        constexpr float kDrinkBase = 2.0f;
        constexpr float kDrinkGrab = 0.28f;         // 腰の袋に手が届いて、瓶を取り出す
        constexpr float kDrinkLift = 0.70f;         // 口元に着く
        constexpr float kDrinkGulp = 0.95f;         // 飲み込む (ここで回復する)
        constexpr float kDrinkFinish = 1.45f;       // 飲み終わって、口から離す
        constexpr float kDrinkStow = 1.66f;         // 袋にしまう (瓶が消える)
        constexpr float kDrinkRelease = 1.70f;      // 手を刀へ戻し始める
        const Vector3 kPouch{ 1.0f, 0.25f, 0.3f };              // 腰の袋 (胴体の空間。キャラの左の腰の少し後ろ)
        const Vector3 kMouthOnHead{ 0.0f, -0.22f, -0.82f };     // 口 (HeadMesh の空間)

        // 丸まった体
        constexpr Pose kTuck{ 1.25f, -80.0f, -55.0f, -0.7f, 1.1f, 0.0f, -0.2f, 1.0f, 0.0f, -10.0f, 0.0f, -0.3f };

        void SetJoint(JointComponent* joint, const Vector3& degrees) {
            if (!joint) return;
            joint->SetAngle(degrees);
            joint->SnapToTarget();
        }
    }

    // 刀の角度から、両手の真ん中の位置を決める (表の間は直線でつなぐ)
    Vector3 HunterPlayerController::GripPosition(float swordAngle) {
        float a = std::fmod(swordAngle, 360.0f);
        if (a < 0.0f) a += 360.0f;
        const size_t count = sizeof(kGripKeys) / sizeof(kGripKeys[0]);
        for (size_t i = 0; i + 1 < count; ++i) {
            const GripKey& k0 = kGripKeys[i];
            const GripKey& k1 = kGripKeys[i + 1];
            if (a > k1.angle) continue;
            const float u = (a - k0.angle) / (k1.angle - k0.angle);
            return Vector3{ k0.position.x + (k1.position.x - k0.position.x) * u,
                            k0.position.y + (k1.position.y - k0.position.y) * u,
                            k0.position.z + (k1.position.z - k0.position.z) * u };
        }
        return kGripKeys[0].position;
    }

    float HunterPlayerController::Smooth01(float t) {
        t = (std::clamp)(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // 歩き / 走りの足の運び。speed 0 〜 1 で、ゆっくり歩く 〜 走る (両足が浮く瞬間がある) を混ぜる
    HunterPlayerController::Gait HunterPlayerController::MakeGait(float speed) {
        const float k = (std::clamp)(speed, 0.0f, 1.0f);
        auto mix = [k](float walk, float run) { return walk + (run - walk) * k; };
        Gait g;
        g.duty = mix(0.62f, 0.33f);     // 1 周期のうち足が地面に着いている割合
        g.stride = mix(0.80f, 1.35f);   // 腰の真下から、足を前後に出す距離
        g.lift = mix(0.35f, 0.95f);     // 足を運ぶときに上げる高さ
        g.lean = mix(-9.0f, -17.0f);    // 前傾
        g.rootY = mix(2.85f, 2.62f);    // 腰の高さ (歩幅を広げるほど低く)
        g.bob = mix(0.04f, 0.10f);      // 腰の上下
        return g;
    }

    // phase (0 〜 1) のときの片足の位置。前半 (duty まで) は地面に着いて後ろへ、残りは上げて前へ運ぶ。-Z が前
    void HunterPlayerController::FootOnGait(const Gait& g, float phase, float& z, float& lift, float& pitch) {
        const float f = phase - std::floor(phase);
        if (f < g.duty) {
            // 着地 : 体の速さで後ろへ。かかとから着いて (つま先が上) → 足の裏全体 → つま先で蹴る
            const float u = f / g.duty;
            z = -g.stride + 2.0f * g.stride * u;
            lift = 0.0f;
            pitch = u < 0.6f ? 8.0f * (1.0f - Smooth01(u / 0.3f)) : -25.0f * Smooth01((u - 0.6f) / 0.4f);
        } else {
            // 運ぶ : 蹴った足を後ろで持ち上げ (膝が曲がる)、膝から前へ出して、着地の前に伸ばす
            const float v = (f - g.duty) / (1.0f - g.duty);
            z = g.stride - 2.0f * g.stride * Smooth01(v);
            // sin(π) が浮動小数の誤差でわずかに負になると pow が NaN を返すので 0 以上にしておく
            const float arc = (std::max)(0.0f, std::sin(kPi * (std::min)(v * 1.1f, 1.0f)));
            lift = g.lift * std::pow(arc, 0.9f);
            pitch = -35.0f + 43.0f * Smooth01(v);
        }
    }

    // ============================================================
    // 準備
    // ============================================================
    void HunterPlayerController::Start() {
        state_ = State::Ground;
        move_ = Move::None;
        moveTime_ = 0.0f;
        time_ = 0.0f;
        verticalVelocity_ = 0.0f;
        grounded_ = false;
        gauge_ = (std::clamp)(startGauge_, 0.0f, 1.0f);
        stamina_ = maxStamina_;
        staminaRegenWait_ = 0.0f;
        enhanced_ = false;
        enhancedTime_ = 0.0f;
        hitStop_ = 0.0f;
        buffered_ = Command::None;
        combiner_.Clear();
        combiner_.window = simultaneousWindow_;
        pose_ = StancePose(-6.0f, 0.0f, 0.0f);
        drinking_ = false;
        drinkTime_ = 0.0f;
        drinkGulped_ = false;
        pendingUseItem_ = false;
        drinkHandWeight_ = 0.0f;
        lockTargetId_ = 0;
        lockTime_ = 0.0f;
        staminaMaxSource_ = std::make_unique<UIGauge::Max>("Hunter Stamina", maxStamina_);
        staminaSource_ = std::make_unique<UIGauge::Data>("Hunter Stamina", stamina_);
        spiritMaxSource_ = std::make_unique<UIGauge::Max>("Hunter Spirit", 1.0f);
        spiritSource_ = std::make_unique<UIGauge::Data>("Hunter Spirit", gauge_);
        enhancedMaxSource_ = std::make_unique<UIGauge::Max>("Hunter Enhanced", 1.0f);
        enhancedSource_ = std::make_unique<UIGauge::Data>("Hunter Enhanced", [this] {
            return enhanced_ && enhancedDuration_ > 0.0f ? enhancedTime_ / enhancedDuration_ : 0.0f;
        });
        ready_ = false;
        rigReady_ = false;
    }

    bool HunterPlayerController::Init() {
        homes_.clear();
        for (uint32_t id : { hitFrontId_, hitThrustId_, hitWideId_, hitHelmId_, hitSweepId_ }) {
            if (id == 0) continue;
            homes_.push_back({ id, owner.WithId(id).GetPosition() });
            owner.WithId(id).SetActive(false);
        }
        // 鬼刃ゲージ / 強化の残り時間 : UIGauge が付いていれば画像を切り取るゲージ (太刀の形)。無ければ幅を縮めるバー
        spiritFillObject_ = owner.WithId(gaugeFillId_);
        spiritGaugeMode_ = gaugeFillId_ != 0 && spiritFillObject_.IsValid() && FindComponent<UIGaugeComponent>(spiritFillObject_) != nullptr;
        enhancedGaugeMode_ = enhancedTimeFillId_ != 0 && owner.WithId(enhancedTimeFillId_).IsValid()
            && FindComponent<UIGaugeComponent>(owner.WithId(enhancedTimeFillId_)) != nullptr;
        if (!spiritGaugeMode_) gaugeBar_.Init(events, spiritFillObject_);
        if (!enhancedGaugeMode_) enhancedBar_.Init(events, owner.WithId(enhancedTimeFillId_));
        // スタミナ : UIGauge が付いていれば画像を切り取るゲージ (色だけ変える)。無ければ幅を縮めるバー
        staminaFillObject_ = owner.WithId(staminaFillId_);
        staminaGaugeMode_ = staminaFillId_ != 0 && staminaFillObject_.IsValid() && FindComponent<UIGaugeComponent>(staminaFillObject_) != nullptr;
        if (!staminaGaugeMode_) staminaBar_.Init(events, staminaFillObject_);
        if (heldPotionId_ != 0) owner.WithId(heldPotionId_).SetActive(false);
        if (lockMarkerId_ != 0) owner.WithId(lockMarkerId_).SetActive(false);
        rigReady_ = InitRig();
        return true;
    }

    JointComponent* HunterPlayerController::FindJoint(const char* name, GameObject* outObject) {
        const GameObject part = owner.FindInChildren(name);
        if (outObject) *outObject = part;
        if (!part.IsValid() || part.GetId() == 0 || !events) return nullptr;
        if (const auto* components = events->GetComponents(part.GetId())) {
            for (Component* c : *components) {
                if (auto* joint = dynamic_cast<JointComponent*>(c)) return joint;
            }
        }
        return nullptr;
    }

    bool HunterPlayerController::InitRig() {
        rig_ = owner.FindInChildren("HunterRig");
        roll_ = owner.FindInChildren("HunterRoll");
        ground_ = owner.FindInChildren("HunterGround");
        root_ = owner.FindInChildren("HunterRoot");
        swordPivot_ = owner.FindInChildren("SwordPivot");
        swordNormal_ = owner.FindInChildren("SwordNormal");
        swordSpirit_ = owner.FindInChildren("SwordSpirit");
        headMesh_ = owner.FindInChildren("HeadMesh");
        torsoJoint_ = FindJoint("Torso", &torso_);
        neckJoint_ = FindJoint("Neck");
        const char* sides[2] = { "L_", "R_" };
        for (int i = 0; i < 2; ++i) {
            const std::string s = sides[i];
            arms_[i].pitch = FindJoint((s + "Shoulder").c_str(), &arms_[i].shoulder);
            arms_[i].roll = FindJoint((s + "ArmRoll").c_str());
            arms_[i].elbow = FindJoint((s + "Elbow").c_str());
            legs_[i].hipJoint = FindJoint((s + "Hip").c_str(), &legs_[i].hip);
            legs_[i].knee = FindJoint((s + "Knee").c_str());
            legs_[i].ankle = FindJoint((s + "Ankle").c_str());
        }
        const bool ok = rig_.IsValid() && roll_.IsValid() && ground_.IsValid() && root_.IsValid() && torso_.IsValid()
            && swordPivot_.IsValid() && torsoJoint_ && legs_[0].hipJoint && legs_[1].hipJoint && arms_[0].pitch && arms_[1].pitch;
        if (ok) rigYaw_ = rig_.GetRotation().y;
        return ok;
    }

    Vector3 HunterPlayerController::HomeOf(uint32_t id) const {
        for (const Home& h : homes_) if (h.id == id) return h.position;
        return Vector3{ 0.0f, 0.0f, 0.0f };
    }

    // ============================================================
    // 毎フレーム
    // ============================================================
    void HunterPlayerController::Update(float dt) {
        dt = (std::clamp)(dt, 0.0f, 0.05f);
        if (dt <= 0.0f || !owner.IsValid()) return;
        if (!ready_) ready_ = Init();
        time_ += dt;

        if (state_ == State::Defeated) {
            defeatTime_ += dt;
            Pose fall = actionStartPose_;
            fall.rootY = 1.65f;
            fall.lean = -58.0f;
            fall.head = -22.0f;
            fall.frontZ = -0.85f;
            fall.frontLift = 0.12f;
            fall.backZ = 0.8f;
            fall.backLift = 0.0f;
            fall.swordAngle += 42.0f;
            fall.swordSweep = 32.0f;
            fall.swordReach = 0.35f;
            Pose down = fall;
            down.rootY = 1.15f;
            down.lean = -88.0f;
            down.head = -32.0f;
            down.frontZ = -1.0f;
            down.frontLift = 0.0f;
            down.frontPitch = -12.0f;
            down.backZ = 0.95f;
            down.backLift = 0.0f;
            down.backPitch = 8.0f;
            down.swordAngle += 28.0f;
            down.swordSweep = 48.0f;
            down.swordReach = 0.6f;
            const float fallT = Smooth01((std::min)(defeatTime_ / 0.42f, 1.0f));
            const float settleT = Smooth01((std::max)(0.0f, (defeatTime_ - 0.42f) / 0.5f));
            pose_ = Lerp(Lerp(actionStartPose_, fall, fallT), down, settleT);
            if (rigReady_) ApplyPose(pose_, 0.0f, 0.0f, 0.0f, dt);
            return;
        }
        // クエストが終わった後 (クリアのカメラが回っている間) も、動かせる (攻撃は当たらない : OnBladeHit / HelmSlashHit)

        float moveX = 0.0f;
        bool rollPressed = false, rollHeld = false;
        ReadInput(moveX, rollPressed, rollHeld);
        inputX_ = moveX;

        // スクリプトから回復薬を使うように頼まれた : 飲めるなら飲み始めて、結果を知らせる
        if (pendingUseItem_) {
            pendingUseItem_ = false;
            Raise(StartDrink() ? "Hunter.ItemStart" : "Hunter.ItemBusy");
        }

        if (enhanced_) {
            enhancedTime_ -= dt;
            if (enhancedTime_ <= 0.0f) { enhanced_ = false; enhancedTime_ = 0.0f; }
        }

        // 当たった瞬間の手応え (ヒットストップ) : 少しの間、技の時間を止める
        const bool frozen = hitStop_ > 0.0f;
        float walked = 0.0f;
        if (frozen) {
            hitStop_ = (std::max)(0.0f, hitStop_ - dt);
        } else {
            TryConsumeBuffer(moveX);
            if (drinking_) UpdateDrink(dt);
            switch (state_) {
            case State::Attack: UpdateAttack(dt); break;
            case State::Roll:   UpdateRoll(dt); break;
            case State::Knocked: UpdateKnock(dt); break;
            default: {
                const float before = owner.GetWorldPosition().x;
                UpdateGround(dt, moveX, rollPressed, rollHeld);
                walked = std::fabs(owner.GetWorldPosition().x - before);
                break;
            }
            }
            UpdateGravity(dt);
        }
        UpdateStamina(dt);

        UpdateHitbox(frozen ? 0.0f : dt);
        UpdateHurtboxes();
        if (rigReady_) UpdateBody(frozen ? 0.0f : dt, walked);
        UpdateLockOn(dt);
        if (swordNormal_.IsValid() && swordNormal_.IsActive() == enhanced_) swordNormal_.SetActive(!enhanced_);
        if (swordSpirit_.IsValid() && swordSpirit_.IsActive() != enhanced_) swordSpirit_.SetActive(enhanced_);
        UpdateUI();
        UpdateComboGuide(dt);
    }

    void HunterPlayerController::ReadInput(float& moveX, bool& rollPressed, bool& rollHeld) {
        Input* input = Input::GetInstance();
        const bool pad = useGamePad_ && input->IsGamePadConnected();
        if (input->IsKeyDown(leftKey_)) moveX -= 1.0f;
        if (input->IsKeyDown(rightKey_)) moveX += 1.0f;
        if (pad && std::fabs(input->GetLeftStickX()) > 0.25f) moveX += input->GetLeftStickX();
        moveX = (std::clamp)(moveX, -1.0f, 1.0f);

        rollPressed = input->IsKeyTriggered(rollKey_) || (pad && input->IsGamePadButtonTriggered(Input::GamePadButton::A));
        rollHeld = input->IsKeyDown(rollKey_) || (pad && input->IsGamePadButtonDown(Input::GamePadButton::A));

        uint8_t pressed = 0;
        if (input->IsKeyTriggered(attack1Key_) || (pad && input->IsGamePadButtonTriggered(Input::GamePadButton::Y))) pressed |= Hunter::InputCombiner::kAttack1;
        if (input->IsKeyTriggered(attack2Key_) || (pad && input->IsGamePadButtonTriggered(Input::GamePadButton::B))) pressed |= Hunter::InputCombiner::kAttack2;
        const bool rightTrigger = pad && input->GetRightTrigger() > 0.5f;
        if (input->IsKeyTriggered(attack3Key_) || (rightTrigger && !previousRightTrigger_)) pressed |= Hunter::InputCombiner::kAttack3;
        previousRightTrigger_ = rightTrigger;
        // 強化中は、攻撃3 を押しっぱなしにしたまま攻撃1 でも 3+1 (突進突き) にする
        const bool attack3Held = input->IsKeyDown(attack3Key_) || rightTrigger;
        if (enhanced_ && attack3Held && (pressed & Hunter::InputCombiner::kAttack1)) pressed |= Hunter::InputCombiner::kAttack3;

        combiner_.window = simultaneousWindow_;
        combiner_.Press(pressed, time_);
        const Command command = combiner_.Poll(time_, enhanced_);
        if (command != Command::None) { buffered_ = command; bufferTime_ = time_; }

        // 方向を入れてスペース = ローリング (止まっていたら、しゃがみ。UpdateGround で扱う)
        if (rollPressed && std::fabs(moveX) > 0.2f) {
            buffered_ = Command::Roll;
            bufferTime_ = time_;
            rollDirection_ = moveX < 0.0f ? -1.0f : 1.0f;
        }
        if (buffered_ != Command::None && time_ - bufferTime_ > inputBuffer_) buffered_ = Command::None;
    }

    bool HunterPlayerController::CanAct() const {
        if (drinking_) return false;        // 回復薬を飲んでいる間は、技を出さない
        switch (state_) {
        case State::Ground:
        case State::Crouch: return true;
        case State::Roll:   return moveTime_ >= kRollCancel * (rollDuration_ / kRollBase);
        case State::Attack: return moveTime_ >= Hunter::GetMove(move_).cancelTime;
        case State::Knocked:
        case State::Defeated: return false;
        }
        return false;
    }

    // ローリングを出せるか : 後隙が終わる (攻撃できるようになる) evadeLead 秒前から。攻撃判定が出ている間はだめ
    bool HunterPlayerController::CanEvade() const {
        if (drinking_) return false;        // 飲んでいる間はローリングもしない
        switch (state_) {
        case State::Ground:
        case State::Crouch:
            return true;
        case State::Roll: {
            const float scale = rollDuration_ / kRollBase;
            const float evadeTime = (std::max)(kRollCancel * scale - evadeLead_, kRollInvincibleEnd * scale);
            return moveTime_ >= evadeTime;
        }
        case State::Attack: {
            // 空中 (兜割りの飛び上がり・落下) ではローリングしない
            if (move_ == Move::HelmLeap || move_ == Move::HelmFall) return false;
            const MoveData& data = Hunter::GetMove(move_);
            // 技の時間は attackSpeed 倍で進むので、秒を技の時間に直す
            const float lead = evadeLead_ * (std::max)(attackSpeed_, 0.05f);
            const float attackUnlock = data.finisher ? data.duration : data.cancelTime;    // 後隙が終わるとき
            float evadeTime = attackUnlock - lead;
            if (data.finisher) evadeTime = (std::min)(evadeTime, data.cancelTime);         // 締めの技は今までどおり振り切ったら回避できる
            evadeTime = (std::max)(evadeTime, data.hitEnd);
            return moveTime_ >= evadeTime;
        }
        case State::Knocked:
        case State::Defeated:
            return false;
        }
        return false;
    }

    void HunterPlayerController::TryConsumeBuffer(float moveX) {
        if (buffered_ == Command::None) return;
        // 吹き飛んでいる間の入力は捨てる
        if (state_ == State::Knocked) { buffered_ = Command::None; return; }
        // 回復薬を飲んでいる間の入力も捨てる (飲み終わった瞬間に技が暴発しないように)
        if (drinking_) { buffered_ = Command::None; return; }
        // 突進突きから飛び上がった後 : 攻撃ボタンで兜割り。何も押さなければそのまま着地する (ローリングはしない)
        if (state_ == State::Attack && move_ == Move::HelmLeap) {
            const Command command = buffered_;
            buffered_ = Command::None;
            if (command != Command::Roll && !grounded_) StartMove(Move::HelmFall, 0.0f, false);
            return;
        }
        if (buffered_ == Command::Roll) {
            if (!CanEvade()) return;
            buffered_ = Command::None;
            if (stamina_ < rollStaminaCost_) {      // スタミナ切れ : ローリングできない
                Raise("Hunter.NoStamina");
                return;
            }
            StartRoll(rollDirection_);
            return;
        }
        if (!CanAct()) return;
        const Command command = buffered_;
        buffered_ = Command::None;
        // 締めの技 : 振り切って体勢を戻すまで、攻撃はできない (ローリングだけ)
        if (state_ == State::Attack && Hunter::GetMove(move_).finisher) return;
        const Move current = state_ == State::Attack ? move_ : Move::None;
        const Move next = Hunter::NextMove(current, command, gauge_, enhanced_);
        if (next != Move::None) StartMove(next, moveX, true);
    }

    void HunterPlayerController::StartMove(Move move, float moveX, bool allowTurn) {
        SetHitbox(activeHitbox_, false);
        if (allowTurn && std::fabs(moveX) > 0.2f) facing_ = moveX < 0.0f ? -1.0f : 1.0f;   // 技の出だしで向きを変えられる
        else if (allowTurn) {
            // ロックオン中、方向を入れていなければ相手の方を向いて出す
            float targetX = 0.0f;
            if (LockTargetX(targetX) && std::fabs(targetX - owner.GetWorldPosition().x) > 0.3f) facing_ = targetX < owner.GetWorldPosition().x ? -1.0f : 1.0f;
        }
        state_ = State::Attack;
        const Move previousMove = move_;
        move_ = move;
        moveTime_ = 0.0f;
        actionStartPose_ = pose_;
        hitConfirmed_ = false;
        multiHitTimer_ = 0.0f;
        enteredEnhancedThisMove_ = false;
        stepDecided_ = false;
        stepDistance_ = 0.0f;
        stepLegs_ = false;
        // 兜割りの着地 : 落ちながら斬った相手がいれば、最初から捕まえておく
        // (落ちる → 着地で同じ当たり判定を使い続けるので、着地の瞬間に当たり直さないことがある)
        helmTargetId_ = (move == Move::HelmLand && previousMove == Move::HelmFall) ? helmFallTargetId_ : 0;
        if (move == Move::HelmFall) helmFallTargetId_ = 0;
        helmSlashSpawned_ = false;

        if (move == Move::SpiritBig) {
            // 2/3 を使う。満タンだった分は残す
            gauge_ = (std::max)(0.0f, gauge_ - Hunter::kSpiritCost);
        } else if (move == Move::HelmLeap) {
            verticalVelocity_ = helmLeapSpeed_;
            grounded_ = false;
            // 飛び上がる前に押していた攻撃は使わない (空中で押し直したときだけ兜割り)
            buffered_ = Command::None;
            combiner_.Clear();
        }
        Raise(std::string("Hunter.") + Hunter::GetMove(move).name);
    }

    void HunterPlayerController::StartRoll(float direction) {
        SetHitbox(activeHitbox_, false);
        state_ = State::Roll;
        move_ = Move::None;
        moveTime_ = 0.0f;
        facing_ = direction;
        actionStartPose_ = pose_;
        stamina_ = (std::max)(0.0f, stamina_ - rollStaminaCost_);
        staminaRegenWait_ = staminaRegenDelay_;
        Raise("Hunter.Roll");
    }

    // スタミナ : ローリング中は回復しない。終わって少したってから回復する
    void HunterPlayerController::UpdateStamina(float dt) {
        if (state_ == State::Roll) {
            staminaRegenWait_ = staminaRegenDelay_;
            return;
        }
        if (staminaRegenWait_ > 0.0f) {
            staminaRegenWait_ -= dt;
            return;
        }
        stamina_ = (std::min)(maxStamina_, stamina_ + staminaRegen_ * dt);
    }

    void HunterPlayerController::EndAction() {
        SetHitbox(activeHitbox_, false);
        state_ = State::Ground;
        move_ = Move::None;
        moveTime_ = 0.0f;
    }

    // ============================================================
    // 攻撃
    // ============================================================
    void HunterPlayerController::UpdateAttack(float dt) {
        const MoveData& data = Hunter::GetMove(move_);
        const float previous = moveTime_;
        moveTime_ += dt * (std::max)(attackSpeed_, 0.05f);
        const float t = moveTime_;

        // 技ごとの踏み込み / 下がり
        if (IsVerticalSlash(move_)) {
            // 縦斬り : 振りかぶる瞬間の入力で決める。前を押していれば 2 歩踏み込み、押していなければほぼその場
            const float stepStart = VerticalStepStart(data);
            if (!stepDecided_ && t >= stepStart) {
                stepDecided_ = true;
                const bool forward = inputX_ * facing_ > 0.3f;
                stepDistance_ = forward ? verticalStepForward_ : verticalStepNeutral_;
                stepLegs_ = forward;
            }
            if (stepDecided_ && data.stepEnd > stepStart) {
                auto progress = [&](float time) { return Smooth01((time - stepStart) / (data.stepEnd - stepStart)); };
                MoveX(facing_ * stepDistance_ * (progress(t) - progress(previous)));
            }
        } else if (data.stepDistance != 0.0f && data.stepEnd > data.stepStart) {
            auto progress = [&](float time) { return Smooth01((time - data.stepStart) / (data.stepEnd - data.stepStart)); };
            MoveX(facing_ * data.stepDistance * (progress(t) - progress(previous)));
        }

        // 大きな横なぎ : 振り抜いたところで強化状態に入る
        if (move_ == Move::SpiritBig && !enteredEnhancedThisMove_ && t >= data.hitStart) {
            enteredEnhancedThisMove_ = true;
            enhanced_ = true;
            enhancedTime_ = enhancedDuration_;
            Raise("Hunter.Enhanced");
        }

        // 兜割りの着地 : 着地した所に赤い一閃 → 少し遅れて、捕まえた相手に連続で当たる
        if (move_ == Move::HelmLand) {
            if (!helmSlashSpawned_) SpawnHelmSlash();
            for (int i = 0; i < Hunter::kHelmSlashCount; ++i) {
                const float hitTime = Hunter::HelmSlashTime(i);
                if (previous < hitTime && t >= hitTime) HelmSlashHit(i);
            }
        }

        // 兜割りを振り終えたら (一閃の連続ヒットが終わったら)、強化状態が終わる
        if (move_ == Move::HelmLand && enhanced_ && t >= Hunter::HelmSlashTime(Hunter::kHelmSlashCount - 1) + 0.08f) {
            enhanced_ = false;
            enhancedTime_ = 0.0f;
            Raise("Hunter.EnhancedEnd");
        }

        switch (move_) {
        case Move::ThrustDash:
            // 突進突きが当たったら、飛び上がって兜割りへ
            if (hitConfirmed_ && t >= hitConfirmTime_ + kHelmBranchDelay) {
                StartMove(Move::HelmLeap, 0.0f, false);
                return;
            }
            break;
        case Move::HelmLeap:
            // 上がっている間だけ少し前へ。攻撃ボタンが押されなければ、その場に落ちて着地する (TryConsumeBuffer で兜割りへ)
            if (verticalVelocity_ > 0.0f) MoveX(facing_ * 1.5f * dt);
            if (grounded_ && t > 0.1f) {
                EndAction();
                Raise("Hunter.LeapLand");
            }
            return;
        case Move::HelmFall:
            // 刀を振り下ろしながら一気に落ちる。着地したら着地の斬り
            verticalVelocity_ = (std::min)(verticalVelocity_, -6.0f) - gravity_ * dt;
            if (grounded_ || t >= data.duration) StartMove(Move::HelmLand, 0.0f, false);
            return;
        default:
            break;
        }

        if (t >= data.duration) EndAction();
    }

    void HunterPlayerController::UpdateRoll(float dt) {
        const float previous = moveTime_;
        moveTime_ += dt;
        const float scale = rollDuration_ / kRollBase;
        auto progress = [&](float time) { return Smooth01((time / scale - 0.02f) / 0.48f); };
        MoveX(facing_ * rollDistance_ * (progress(moveTime_) - progress(previous)));
        if (moveTime_ >= rollDuration_) EndAction();
    }

    // ============================================================
    // 被弾 : 吹き飛ぶ → 倒れる → 起き上がる
    // ============================================================
    void HunterPlayerController::TakeHit(float attackerX) {
        if (!owner.IsValid() || state_ == State::Knocked) return;
        CancelDrink();      // 飲んでいる途中なら中断 (回復はしない)
        // 兜割りの途中で被弾しても、強化状態は終わる
        if (state_ == State::Attack && move_ == Move::HelmLand && enhanced_) {
            enhanced_ = false;
            enhancedTime_ = 0.0f;
        }
        SetHitbox(activeHitbox_, false);
        const float x = owner.GetWorldPosition().x;
        knockDirection_ = x >= attackerX ? 1.0f : -1.0f;
        facing_ = -knockDirection_;             // 相手の方を向いたまま後ろへ飛ぶ
        state_ = State::Knocked;
        move_ = Move::None;
        moveTime_ = 0.0f;
        knockLanded_ = false;
        knockLandTime_ = 0.0f;
        verticalVelocity_ = knockbackUp_;
        grounded_ = false;
        hitStop_ = 0.0f;
        buffered_ = Command::None;
        combiner_.Clear();
        actionStartPose_ = pose_;
        Raise("Hunter.Knockback");
    }

    void HunterPlayerController::UpdateKnock(float dt) {
        moveTime_ += dt;
        if (!knockLanded_) {
            MoveX(knockDirection_ * knockbackSpeed_ * dt);
            if ((grounded_ && moveTime_ > 0.1f) || moveTime_ > 3.0f) {
                knockLanded_ = true;
                knockLandTime_ = moveTime_;
                Raise("Hunter.KnockLand");
            }
            return;
        }
        // 着地 : 少しすべって止まり、倒れたまま待ってから起き上がる
        const float down = moveTime_ - knockLandTime_;
        const float slide = (std::max)(0.0f, 1.0f - down / 0.2f);
        MoveX(knockDirection_ * knockbackSpeed_ * 0.4f * slide * dt);
        if (down >= knockDownTime_) EndAction();
    }

    void HunterPlayerController::UpdateGround(float dt, float moveX, bool rollPressed, bool rollHeld) {
        if (state_ == State::Crouch) {
            if (!rollHeld) state_ = State::Ground;
            return;     // しゃがみ中は動かない
        }
        if (rollPressed && std::fabs(moveX) <= 0.2f && grounded_ && !drinking_) {
            state_ = State::Crouch;
            return;
        }
        if (std::fabs(moveX) > 0.2f) {
            facing_ = moveX < 0.0f ? -1.0f : 1.0f;
            // 回復薬を飲んでいる間は、ゆっくり歩く
            MoveX(moveX * moveSpeed_ * (drinking_ ? drinkMoveScale_ : 1.0f) * dt);
        } else {
            // ロックオン中は、止まっていれば相手の方を向く
            float targetX = 0.0f;
            const float x = owner.GetWorldPosition().x;
            if (LockTargetX(targetX) && std::fabs(targetX - x) > 0.3f) facing_ = targetX < x ? -1.0f : 1.0f;
        }
    }

    void HunterPlayerController::UpdateGravity(float dt) {
        verticalVelocity_ -= gravity_ * dt;
        Vector3 position = owner.GetWorldPosition();
        grounded_ = false;
        if (MoveAxis(position, 1, verticalVelocity_ * dt)) {
            grounded_ = verticalVelocity_ < 0.0f;
            verticalVelocity_ = 0.0f;
        }
        owner.SetWorldPosition(position);
    }

    // ============================================================
    // 攻撃判定
    // ============================================================
    uint32_t HunterPlayerController::HitboxId(Hitbox hitbox) const {
        switch (hitbox) {
        case Hitbox::Front:  return hitFrontId_;
        case Hitbox::Thrust: return hitThrustId_;
        case Hitbox::Wide:   return hitWideId_;
        case Hitbox::Helm:   return hitHelmId_;
        case Hitbox::Sweep:  return hitSweepId_;
        default:             return 0;
        }
    }

    void HunterPlayerController::SetHitbox(Hitbox hitbox, bool active) {
        const uint32_t id = HitboxId(hitbox);
        if (id == 0) { if (!active) activeHitbox_ = Hitbox::None; return; }
        GameObject object = owner.WithId(id);
        if (active) {
            Vector3 position = HomeOf(id);
            position.x = facing_ * std::fabs(position.x);
            object.SetPosition(position);
            activeHitbox_ = hitbox;
        } else if (activeHitbox_ == hitbox) {
            activeHitbox_ = Hitbox::None;
        }
        if (object.IsActive() != active) object.SetActive(active);
    }

    void HunterPlayerController::UpdateHitbox(float dt) {
        if (state_ != State::Attack) { SetHitbox(activeHitbox_, false); return; }
        const MoveData& data = Hunter::GetMove(move_);
        const bool inWindow = data.hitbox != Hitbox::None && moveTime_ >= data.hitStart && moveTime_ < data.hitEnd;
        if (!inWindow) { SetHitbox(activeHitbox_, false); return; }
        if (activeHitbox_ != data.hitbox) SetHitbox(activeHitbox_, false);
        // 何度も当たる技は、間隔ごとに判定を 1 フレーム切って入れ直す
        if (data.multiHitInterval > 0.0f) {
            multiHitTimer_ += dt;
            if (multiHitTimer_ >= data.multiHitInterval) {
                multiHitTimer_ = 0.0f;
                SetHitbox(data.hitbox, false);
                return;
            }
        }
        SetHitbox(data.hitbox, true);
    }

    void HunterPlayerController::OnBladeHit(GameObject blade, GameObject target) {
        if (state_ != State::Attack) return;
        if (questEnding_) return;           // クエストが終わった後は当たらない (倒れていく猿に火花や数字を出さない)
        const MoveData& data = Hunter::GetMove(move_);
        if (move_ == Move::HelmFall || move_ == Move::HelmLand) {
            // 兜割り (落ちている間・着地) : ここではダメージを与えず、相手を捕まえておく (着地の一閃の 5 段ヒットだけで当てる)
            uint32_t& captured = move_ == Move::HelmFall ? helmFallTargetId_ : helmTargetId_;
            if (captured != 0) return;
            uint32_t id = target.GetId();
            for (int guard = 0; guard < 16 && id != 0 && events; ++guard) {
                bool found = false;
                if (const auto* components = events->GetComponents(id)) {
                    for (Component* c : *components) {
                        if (dynamic_cast<MonsterHealth*>(c)) { found = true; break; }
                    }
                }
                if (found) { captured = id; break; }
                id = owner.WithId(id).GetParentId();
            }
            if (move_ == Move::HelmLand && helmTargetId_ != 0) {
                if (!hitConfirmed_) hitConfirmTime_ = moveTime_;
                hitConfirmed_ = true;
            }
            return;
        }
        float damage = data.damage * attackScale_;
        if (enhanced_) damage *= enhancedDamageScale_;

        // 当たった相手 (か、その親) の MonsterHealth を減らす
        uint32_t id = target.GetId();
        for (int guard = 0; guard < 16 && id != 0 && events; ++guard) {
            bool found = false;
            if (const auto* components = events->GetComponents(id)) {
                for (Component* c : *components) {
                    if (auto* health = dynamic_cast<MonsterHealth*>(c)) { health->TakeDamage(damage); found = true; break; }
                }
            }
            if (found) break;
            id = owner.WithId(id).GetParentId();
        }

        gauge_ = (std::min)(1.0f, gauge_ + data.gaugeGain);
        hitStop_ = (std::max)(hitStop_, data.hitStop);
        if (!hitConfirmed_) hitConfirmTime_ = moveTime_;
        hitConfirmed_ = true;
        SpawnHitFeedback(blade, target, damage);
        Raise("Hunter.Hit");
    }

    // 当たった所に火花を出し、ダメージの数字を出す
    void HunterPlayerController::SpawnHitFeedback(GameObject blade, GameObject target, float damage) {
        const Vector3 b = blade.GetWorldPosition();
        const Vector3 t = target.GetWorldPosition();
        const Vector3 point{ (b.x + t.x) * 0.5f, b.y, b.z - 0.6f };   // 刀と相手の間。少し手前 (カメラ側) に出す
        auto burst = [&](uint32_t id, int count) {
            if (id == 0) return;
            GameObject fx = owner.WithId(id);
            if (!fx.IsValid()) return;
            if (!fx.IsActive()) fx.SetActive(true);
            fx.SetWorldPosition(point);
            if (auto* emitter = FindComponent<ParticleEmitterComponent>(fx)) emitter->Burst(count);
        };
        burst(hitSparkId_, enhanced_ ? 22 : 14);
        burst(hitFlashId_, 1);
        if (hitEffectId_ != 0) {
            GameObject effect = Instantiate(hitEffectId_, owner.WithId(hitEffectId_).GetWorldPosition());
            if (effect.IsValid()) {
                if (auto* e = FindComponent<HitEffect>(effect)) {
                    // 光の筋の傾き : 突きは水平、斬りは斜め (向きで左右反転)。毎回少しずらす
                    static int counter = 0;
                    const float jitter = static_cast<float>((counter++ % 5) - 2) * 6.0f;
                    const bool thrust = Hunter::GetMove(move_).hitbox == Hitbox::Thrust;
                    // 逆袈裟 (左下から右上へ切り上げ) は、筋を逆に傾ける
                    const float slant = move_ == Move::Vertical3 ? 28.0f : -22.0f;
                    const float angle = (thrust ? 0.0f : slant * facing_) + jitter;
                    const bool strong = enhanced_ || damage >= 45.0f;
                    e->Setup(point, cameraId_, angle, strong);
                }
            }
        }
        if (damageTextId_ != 0) {
            GameObject popup = Instantiate(damageTextId_, owner.WithId(damageTextId_).GetWorldPosition());
            if (popup.IsValid()) {
                if (auto* p = FindComponent<DamagePopup>(popup)) {
                    p->Setup(Vector3{ point.x, point.y + 0.9f, point.z }, cameraId_, static_cast<int>(std::lround(damage)), enhanced_);
                }
            }
        }
    }

    // ============================================================
    // 兜割りの着地 : 赤い一閃と、連続ヒット
    // ============================================================
    // 着地した所 (兜割りの当たり判定の位置) に、縦の赤い一閃を出す
    void HunterPlayerController::SpawnHelmSlash() {
        helmSlashSpawned_ = true;
        Vector3 point = owner.GetWorldPosition();
        if (const uint32_t id = HitboxId(Hitbox::Helm); id != 0) {
            const Vector3 home = HomeOf(id);
            point = point + Vector3{ facing_ * std::fabs(home.x), home.y, home.z };
        }
        point.z -= 0.6f;                    // 少し手前 (カメラ側) に出す
        helmPoint_ = point;
        Raise("Hunter.HelmSlash");          // サウンド用 (PlaySound の event に書ける)
        if (helmSlashEffectId_ == 0) return;
        GameObject effect = Instantiate(helmSlashEffectId_, owner.WithId(helmSlashEffectId_).GetWorldPosition());
        if (!effect.IsValid()) return;
        if (auto* e = FindComponent<HitEffect>(effect)) e->Setup(point, cameraId_, 0.0f, false);
    }

    // 連続ヒットの index 回目 (0 〜)。捕まえた相手にダメージを与え、火花と、1 段ずつ上に登っていくダメージの数字を出す
    void HunterPlayerController::HelmSlashHit(int index) {
        if (helmTargetId_ == 0 || !events) return;
        if (questEnding_) return;           // とどめの後の残りの段は出さない
        GameObject target = owner.WithId(helmTargetId_);
        if (!target.IsValid()) return;
        const MoveData& data = Hunter::GetMove(Move::HelmLand);
        float damage = data.damage * attackScale_;
        if (enhanced_) damage *= enhancedDamageScale_;
        if (const auto* components = events->GetComponents(helmTargetId_)) {
            for (Component* c : *components) {
                if (auto* health = dynamic_cast<MonsterHealth*>(c)) { health->TakeDamage(damage); break; }
            }
        }
        gauge_ = (std::min)(1.0f, gauge_ + data.gaugeGain);
        hitStop_ = (std::max)(hitStop_, data.hitStop);

        // 一閃の上を、下から上へ少しずつずらして光らせる
        const Vector3 point{ helmPoint_.x, helmPoint_.y + 0.25f * static_cast<float>(index) - 0.3f, helmPoint_.z };
        if (hitSparkId_ != 0) {
            GameObject fx = owner.WithId(hitSparkId_);
            if (fx.IsValid()) {
                if (!fx.IsActive()) fx.SetActive(true);
                fx.SetWorldPosition(point);
                if (auto* emitter = FindComponent<ParticleEmitterComponent>(fx)) emitter->Burst(12);
            }
        }
        if (hitEffectId_ != 0) {
            GameObject effect = Instantiate(hitEffectId_, owner.WithId(hitEffectId_).GetWorldPosition());
            if (effect.IsValid()) {
                if (auto* e = FindComponent<HitEffect>(effect)) {
                    // 光の筋は、一閃に交わるように横向きで、毎回少し傾きを変える
                    const float angle = static_cast<float>((index % 3) - 1) * 14.0f;
                    e->Setup(point, cameraId_, angle, index == Hunter::kHelmSlashCount - 1);
                }
            }
        }
        if (damageTextId_ != 0) {
            GameObject popup = Instantiate(damageTextId_, owner.WithId(damageTextId_).GetWorldPosition());
            if (popup.IsValid()) {
                if (auto* p = FindComponent<DamagePopup>(popup)) {
                    p->SetupStacked(Vector3{ helmPoint_.x, helmPoint_.y + 0.9f, helmPoint_.z }, cameraId_,
                        static_cast<int>(std::lround(damage)), enhanced_, index);
                }
            }
        }
        Raise("Hunter.Hit");
        Raise("Hunter.HelmHit:" + std::to_string(index + 1));     // サウンド用 (1 〜 5 回目)
    }

    // ============================================================
    // やられ判定 : ローリングの無敵中は消す。しゃがみ中は低い方
    // ============================================================
    void HunterPlayerController::UpdateHurtboxes() {
        const float scale = rollDuration_ / kRollBase;
        const bool invincible = (state_ == State::Roll && moveTime_ >= kRollInvincibleStart * scale && moveTime_ < kRollInvincibleEnd * scale)
            || state_ == State::Knocked;     // 吹き飛んで起き上がるまでは当たらない
        const bool crouch = state_ == State::Crouch;
        auto set = [this](uint32_t id, bool active) {
            if (id == 0) return;
            GameObject object = owner.WithId(id);
            if (object.IsActive() != active) object.SetActive(active);
        };
        set(hurtboxId_, !invincible && !crouch);
        set(hurtboxCrouchId_, !invincible && crouch);
    }

    // ============================================================
    // 体 : 姿勢を決めて、関節で組んだモデルに渡す
    // ============================================================
    Pose HunterPlayerController::StancePose(float lean, float lunge, float crouch) {
        Pose p{};
        p.rootY = 2.95f - 0.5f * lunge - 1.05f * crouch;
        p.lean = lean;
        p.head = 4.0f + (std::max)(0.0f, -lean) * 0.4f;     // 前かがみでも前を見る
        p.frontZ = -0.5f - 0.65f * lunge - 0.1f * crouch;
        p.backZ = 0.6f + 0.35f * lunge + 0.2f * crouch;
        p.frontLift = p.backLift = 0.0f;
        p.frontPitch = p.backPitch = 0.0f;
        // 下段の構え : 刀を体の前で斜め下へ垂らし、切っ先を少し手前 (カメラ側) へ向ける
        //   (地面に対して 20 度下向き = 正面の水平 90 度 + 20 度。刀は体の右側を前へ伸びる)
        p.swordAngle = 110.0f;
        p.swordSweep = 15.0f;
        p.swordReach = 0.0f;
        return p;
    }

    Pose HunterPlayerController::FromKey(const BladeKey& key) {
        Pose p = StancePose(key.lean, key.lunge, key.crouch);
        p.swordAngle = key.angle;
        p.swordSweep = key.sweep;
        p.swordReach = key.reach;
        p.handWeight = key.handWeight;
        p.handX = key.handX;
        p.handY = key.handY;
        p.handZ = key.handZ;
        return p;
    }

    Pose HunterPlayerController::Lerp(const Pose& a, const Pose& b, float t) {
        auto l = [t](float x, float y) { return x + (y - x) * t; };
        // 刀の角度は 360 を越えた値 (背中を回して振る技) もあるので、近い向きを通って補間する
        // (技の終わりの 500 度から構えの 140 度へ戻るときに、逆回りに一回転しないように)
        auto angle = [t](float x, float y) {
            float d = std::fmod(y - x, 360.0f);
            if (d > 180.0f) d -= 360.0f;
            if (d < -180.0f) d += 360.0f;
            return x + d * t;
        };
        return Pose{ l(a.rootY, b.rootY), l(a.lean, b.lean), l(a.head, b.head),
                     l(a.frontZ, b.frontZ), l(a.frontLift, b.frontLift), l(a.frontPitch, b.frontPitch),
                     l(a.backZ, b.backZ), l(a.backLift, b.backLift), l(a.backPitch, b.backPitch),
                     angle(a.swordAngle, b.swordAngle), l(a.swordSweep, b.swordSweep), l(a.swordReach, b.swordReach),
                     l(a.handWeight, b.handWeight), l(a.handX, b.handX), l(a.handY, b.handY), l(a.handZ, b.handZ) };
    }

    void HunterPlayerController::UpdateBody(float dt, float walked) {
        float rollAngle = 0.0f, rollWeight = 0.0f, spin = 0.0f;
        const Pose idle = StancePose(-6.0f, 0.0f, 0.0f);

        if (state_ == State::Attack) {
            // 技 : キーをそのまま使う (出だしだけ、前の姿勢から滑らかに)
            const MoveData& data = Hunter::GetMove(move_);
            Pose target = FromKey(Hunter::SampleKey(data, moveTime_));
            if (stepLegs_ && IsVerticalSlash(move_)) {
                // 縦斬りの 2 歩の踏み込み : 前足 → 後ろ足の順に送り足 (足を上げて前へ運び、着いたら体が追い越していく)
                const float stepStart = VerticalStepStart(data);
                const float u = (moveTime_ - stepStart) / (std::max)(data.stepEnd - stepStart, 1e-3f);
                if (u > 0.0f && u < 1.0f) {
                    const float w = std::sin(2.0f * kPi * u);
                    target.frontZ -= 0.45f * w;
                    target.frontLift += 0.35f * (std::max)(0.0f, w);
                    target.backZ += 0.45f * w;
                    target.backLift += 0.35f * (std::max)(0.0f, -w);
                }
            }
            pose_ = Lerp(actionStartPose_, target, Smooth01(moveTime_ / kBlendTime));
            if (data.bodySpin != 0.0f) spin = data.bodySpin * facing_ * Smooth01((moveTime_ - 0.22f) / 0.3f);
        } else if (state_ == State::Roll) {
            // 前転 : 飛び込んで丸まる → 1 回転 → 起き上がる
            const float t = moveTime_ / (rollDuration_ / kRollBase);
            if (t < 0.1f) {
                const float u = Smooth01(t / 0.1f);
                pose_ = Lerp(actionStartPose_, kTuck, u);
                rollWeight = u;
                rollAngle = -40.0f * u;
            } else if (t < 0.42f) {
                pose_ = kTuck;
                rollWeight = 1.0f;
                rollAngle = -40.0f - 280.0f * ((t - 0.1f) / 0.32f);
            } else {
                const float u = Smooth01((t - 0.42f) / 0.2f);
                pose_ = Lerp(kTuck, idle, u);
                rollWeight = 1.0f - u;
                rollAngle = -320.0f - 40.0f * u;
            }
        } else if (state_ == State::Knocked) {
            // 吹き飛び : 体をのけぞらせる → 着地したら倒れ込む
            Pose target;
            if (!knockLanded_) {
                target = StancePose(28.0f, 0.0f, 0.0f);
                target.head = 25.0f;
                target.swordAngle = -50.0f;
                target.swordSweep = 30.0f;
            } else {
                target = StancePose(-35.0f, 0.0f, 1.0f);
                target.head = 15.0f;
                target.swordAngle = 120.0f;
            }
            pose_ = Lerp(pose_, target, 1.0f - std::exp(-14.0f * dt));
        } else {
            // 構え / 歩き / しゃがみ : 目標の姿勢へ滑らかに寄せる
            Pose target = idle;
            if (state_ == State::Crouch) {
                target = StancePose(-25.0f, 0.0f, 1.0f);
                target.head = 12.0f;
                target.swordAngle = 105.0f;
            }
            const float model = rig_.GetScale().x > 1e-4f ? rig_.GetScale().x : 1.0f;
            walkAmount_ += ((walked > 1e-5f ? 1.0f : 0.0f) - walkAmount_) * (1.0f - std::exp(-10.0f * dt));
            // 構え・しゃがみの姿勢へは滑らかに寄せる。歩き・走りの足はこの後で直接決める
            // (足の周期は速いので、ここで滑らかにすると振れ幅が縮んで小刻みに震えるだけになる)
            pose_ = Lerp(pose_, target, 1.0f - std::exp(-12.0f * dt));
            if (walked > 1e-5f && dt > 0.0f && moveSpeed_ > 1e-4f) {
                // 速さ (0 = 止まる、1 = 普段の走り。飲みながら歩くときは 0.45 くらい)
                const float speed = (std::min)(walked / dt / moveSpeed_, 1.0f);
                gaitSpeed_ += (speed - gaitSpeed_) * (1.0f - std::exp(-8.0f * dt));
            }
            const Gait gait = MakeGait(gaitSpeed_);
            // 地面に着いている足が、体の進んだぶんだけ後ろへ下がるように周期を進める (足が滑らない)
            //   1 周期で進む距離 = 着地中に足が動く距離 (2 × stride) ÷ 着地している割合
            if (walked > 1e-5f) {
                walkPhase_ += (walked / model) * gait.duty / (2.0f * gait.stride);
                walkPhase_ -= std::floor(walkPhase_);
            }
            if (walkAmount_ > 0.01f && state_ == State::Ground) {
                Pose walk = pose_;
                walk.lean = gait.lean;
                walk.head = 4.0f + (std::max)(0.0f, -gait.lean) * 0.4f;
                FootOnGait(gait, walkPhase_, walk.frontZ, walk.frontLift, walk.frontPitch);
                FootOnGait(gait, walkPhase_ + 0.5f, walk.backZ, walk.backLift, walk.backPitch);
                // 腰は着地した足に乗ったとき (着地の真ん中) に一番低く、両足が浮いているときに一番高い (1 周期に 2 回)
                walk.rootY = gait.rootY - gait.bob * std::cos(4.0f * kPi * (walkPhase_ - gait.duty * 0.5f));
                walk.swordAngle = target.swordAngle + 3.0f * std::sin(4.0f * kPi * walkPhase_);
                pose_ = Lerp(pose_, walk, walkAmount_);
            }
            // 念のため : 計算が壊れて NaN が入ったら、構えに戻す (pose_ は前のフレームの値を引き継ぐので、一度入ると戻らない)
            if (!std::isfinite(pose_.rootY + pose_.lean + pose_.head + pose_.frontZ + pose_.frontLift + pose_.frontPitch
                               + pose_.backZ + pose_.backLift + pose_.backPitch + pose_.swordAngle)) {
                pose_ = target;
                walkPhase_ = 0.0f;
            }
        }

        // 空中 : 膝を曲げて足を浮かせる
        const bool airborne = !grounded_ && state_ != State::Roll;
        airAmount_ += ((airborne ? 1.0f : 0.0f) - airAmount_) * (1.0f - std::exp(-12.0f * dt));
        Pose shown = pose_;
        if (airAmount_ > 0.01f) {
            Pose air = shown;
            air.frontZ = -0.6f; air.frontLift = 0.9f; air.frontPitch = -20.0f;
            air.backZ = 0.5f;   air.backLift = 0.6f;  air.backPitch = -20.0f;
            shown = Lerp(shown, air, airAmount_);
        }
        // 回復薬 : 飲むときは顔を上げて、少しのけぞる
        if (drinking_) {
            const DrinkFrame f = SampleDrink(drinkTime_, Vector3{ 0.0f, 3.1f, -0.8f });
            shown.head += (f.head - shown.head) * f.headWeight;
            shown.lean += (f.lean - shown.lean) * f.headWeight;
        }
        ApplyPose(shown, rollAngle, rollWeight, spin, dt);
    }

    void HunterPlayerController::ApplyPose(const Pose& p, float rollAngle, float rollWeight, float spin, float dt) {
        // ---- 向き (モデルの正面は -Z。Y を -90° で +X、+90° で -X を向く) ----
        const float targetYaw = -90.0f * facing_;
        rigYaw_ += (targetYaw - rigYaw_) * (1.0f - std::exp(-16.0f * (std::max)(dt, 0.0f)));
        Vector3 rotation = rig_.GetRotation();
        rotation.y = rigYaw_ + spin;
        rig_.SetRotation(rotation);

        // ---- 前転 : 丸まった体の中心で回す。一番下が地面に付くように中心の高さを変える ----
        const float r = rollAngle * (kPi / 180.0f);
        const float support = std::sqrt(std::pow(kRollHalfLength * std::sin(r), 2.0f) + std::pow(kRollHalfHeight * std::cos(r), 2.0f));
        roll_.SetPosition(Vector3{ 0.0f, kRollCenterY + (support - kRollCenterY) * rollWeight, kRollCenterZ });
        roll_.SetRotation(Vector3{ rollAngle, 0.0f, 0.0f });
        ground_.SetPosition(Vector3{ 0.0f, -kRollCenterY, -kRollCenterZ });

        // ---- 腰と胴体 ----
        root_.SetPosition(Vector3{ 0.0f, p.rootY, 0.0f });
        SetJoint(torsoJoint_, { p.lean, 0.0f, 0.0f });
        SetJoint(neckJoint_, { p.head - p.lean, 0.0f, 0.0f });

        // ---- 脚 (IK) ----
        const Matrix4x4 worldToTorso = Matrix4x4::Inverse(torso_.GetWorldMatrix());
        const Matrix4x4 groundToTorso = Matrix4x4::Multiply(ground_.GetWorldMatrix(), worldToTorso);
        SolveLeg(0, groundToTorso, p.frontZ, p.frontLift, p.frontPitch, p.lean);
        SolveLeg(1, groundToTorso, p.backZ, p.backLift, p.backPitch, p.lean);

        // ---- 刀 : 体の正面で、両手で持つ ----
        // 手は体の正面 (右手がつば側、左手が柄の端側)。sweep の + はキャラの右へ倒す
        Vector3 mid = GripPosition(p.swordAngle);       // 両手の真ん中 (胴体の空間。SwordPivot の親は Torso)
        // 技のキーで手の位置を決めているとき (縦斬りの振りかぶりなど) は、そちらへ寄せる
        const float handWeight = (std::clamp)(p.handWeight, 0.0f, 1.0f);
        mid = Vector3{ mid.x + (p.handX - mid.x) * handWeight, mid.y + (p.handY - mid.y) * handWeight, mid.z + (p.handZ - mid.z) * handWeight };
        mid.z -= p.swordReach;
        // 自動で右へ倒すのは、手の位置を刀の角度で決めているときだけ (キーで手を決めている技は、キーの sweep をそのまま使う)
        swordPivot_.SetRotation(Vector3{ -p.swordAngle, p.swordSweep + AutoSweep(p.swordAngle) * (1.0f - handWeight), 0.0f });
        const Vector3 hold = KeepSwordClear(mid, worldToTorso);
        swordPivot_.SetPosition(hold);

        // ---- 腕 (IK) : 両手を刀の持ち手へ ----
        const Matrix4x4 pivotWorld = swordPivot_.GetWorldMatrix();
        const Vector3 top = Matrix4x4::Transform(kGripTop, pivotWorld);
        const Vector3 bottom = Matrix4x4::Transform(kGripBottom, pivotWorld);
        // arms_[0] (モデルの -X 側) がキャラの右腕 : つば側を持つ。arms_[1] が左腕 : 柄の端側
        Vector3 leftHand = bottom;
        bool showPotion = false;
        Vector3 potionPosition{ 0.0f, 0.0f, 0.0f };
        float potionTilt = 0.0f;
        if (drinking_) {
            // 回復薬 : 左手を刀から離して、腰の袋 → 口元へ (右手だけで刀を持つ)
            Vector3 mouth{ 0.0f, 3.1f, -0.8f };
            if (headMesh_.IsValid()) mouth = Matrix4x4::Transform(Matrix4x4::Transform(kMouthOnHead, headMesh_.GetWorldMatrix()), worldToTorso);
            const DrinkFrame f = SampleDrink(drinkTime_, mouth);
            if (f.weight > 0.0f) {
                const Vector3 handWorld = Matrix4x4::Transform(f.hand, torso_.GetWorldMatrix());
                leftHand = bottom + (handWorld - bottom) * f.weight;
            }
            showPotion = f.potion;
            potionPosition = f.hand;
            potionTilt = f.tilt;
        }
        SolveArm(0, top, worldToTorso);
        SolveArm(1, leftHand, worldToTorso);

        // 手に持つ瓶 (Torso の子) : 手の位置に置いて、瓶の口が口元を向くように傾ける
        if (heldPotionId_ != 0) {
            GameObject potion = owner.WithId(heldPotionId_);
            if (potion.IsValid()) {
                if (potion.IsActive() != showPotion) potion.SetActive(showPotion);
                if (showPotion) {
                    potion.SetPosition(potionPosition);
                    potion.SetRotation(Vector3{ potionTilt, 0.0f, 0.0f });
                    potion.SetScale(Vector3{ potionScale_, potionScale_, potionScale_ });
                }
            }
        }
    }

    // 腰から足首までを、太もも・すねの 2 本で届かせる (横から見た平面の中で。膝は前に出る)
    void HunterPlayerController::SolveLeg(int index, const Matrix4x4& groundToTorso, float z, float lift, float pitch, float lean) {
        Leg& leg = legs_[index];
        if (!leg.hipJoint) return;
        const Vector3 sole{ 0.0f, lift, z };
        const Vector3 ankle = sole - kSoleFromAnkle;
        const Vector3 a = Matrix4x4::Transform(ankle, groundToTorso) - leg.hip.GetPosition();
        const float l1 = kThigh, l2 = kShin;
        float d = std::sqrt(a.y * a.y + a.z * a.z);
        d = (std::clamp)(d, std::fabs(l1 - l2) + 1e-3f, l1 + l2 - 1e-3f);
        const float phi = std::atan2(-a.z, -a.y);      // 真下から前 (-Z) へ
        const float alpha = std::acos((std::clamp)((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f));
        const float knee = std::acos((std::clamp)((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
        const float thigh = (phi + alpha) * kRadToDeg;
        const float bend = -(kPi - knee) * kRadToDeg;
        SetJoint(leg.hipJoint, { thigh, 0.0f, 0.0f });
        SetJoint(leg.knee, { bend, 0.0f, 0.0f });
        SetJoint(leg.ankle, { pitch - (lean + thigh + bend), 0.0f, 0.0f });     // 足の裏の向き (地面に対して pitch)
    }

    // 両手の真ん中 (mid) から SwordPivot の位置を決める。
    // 刀の持ち手 (柄の端 〜 つば) が胴体・頭に入っていたら、外へ押し出す。
    // 切っ先や柄の端が地面より下に行くなら、持ち上げる。どれも胴体の空間
    Vector3 HunterPlayerController::KeepSwordClear(const Vector3& mid, const Matrix4x4& worldToTorso) {
        // 刀の向き (胴体の空間) を求めて、両手の真ん中が mid に来るように SwordPivot を置く
        Vector3 hold = mid;
        {
            swordPivot_.SetPosition(hold);
            const Matrix4x4 pivotToTorso = Matrix4x4::Multiply(swordPivot_.GetWorldMatrix(), worldToTorso);
            const Vector3 origin = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, pivotToTorso);
            const Vector3 axis = Matrix4x4::Transform(Vector3{ 0.0f, 1.0f, 0.0f }, pivotToTorso) - origin;
            hold = hold - axis * kHandMid;
        }
        for (int iteration = 0; iteration < 4; ++iteration) {
            swordPivot_.SetPosition(hold);
            const Matrix4x4 pivotToTorso = Matrix4x4::Multiply(swordPivot_.GetWorldMatrix(), worldToTorso);
            const Vector3 origin = Matrix4x4::Transform(Vector3{ 0.0f, 0.0f, 0.0f }, pivotToTorso);
            Vector3 axis = Matrix4x4::Transform(Vector3{ 0.0f, 1.0f, 0.0f }, pivotToTorso) - origin;
            const float axisLength = Vector3::Length(axis);
            if (axisLength < 1e-5f) break;
            axis = axis * (1.0f / axisLength);
            float deepest = 0.0f;
            Vector3 push{ 0.0f, 0.0f, 0.0f };
            for (int k = 0; k <= 10; ++k) {
                const float t = kPommel + (kGripTop.y - kPommel) * (static_cast<float>(k) / 10.0f);
                const Vector3 point = origin + axis * t;
                // 胴体 (縦の筒) : 横へ押し出す
                if (point.y > kTorsoBottom && point.y < kTorsoTop) {
                    const float r = std::sqrt(point.x * point.x + point.z * point.z);
                    if (r < kTorsoRadius && kTorsoRadius - r > deepest) {
                        deepest = kTorsoRadius - r;
                        const Vector3 dir = r > 1e-3f ? Vector3{ point.x / r, 0.0f, point.z / r } : Vector3{ -1.0f, 0.0f, 0.0f };
                        push = dir * deepest;
                    }
                }
                // 頭 (球) : 中心から外へ
                const Vector3 fromHead = point - kHeadCenter;
                const float d = Vector3::Length(fromHead);
                if (d < kHeadRadius && kHeadRadius - d > deepest) {
                    deepest = kHeadRadius - d;
                    push = (d > 1e-3f ? fromHead * (1.0f / d) : Vector3{ 0.0f, 1.0f, 0.0f }) * deepest;
                }
            }
            // 左手 : 胴体の中心から kLeftHandClear 以上離す (左腕が折りたたまれて胴体に入らないように)
            {
                const Vector3 hand = origin + axis * kGripBottom.y;
                if (hand.y > kTorsoBottom && hand.y < kTorsoTop + 0.3f) {
                    const float r = std::sqrt(hand.x * hand.x + hand.z * hand.z);
                    if (r < kLeftHandClear && kLeftHandClear - r > deepest) {
                        deepest = kLeftHandClear - r;
                        const Vector3 dir = r > 1e-3f ? Vector3{ hand.x / r, 0.0f, hand.z / r } : Vector3{ 0.0f, 0.0f, -1.0f };
                        push = dir * deepest;
                    }
                }
            }
            if (deepest <= 1e-3f) break;
            hold = hold + push * 1.05f;
        }
        // 地面 : 切っ先・柄の端の低い方が、足元より少し上に来るまで手を持ち上げる
        if (ground_.IsValid()) {
            swordPivot_.SetPosition(hold);
            const Matrix4x4 pivotWorld = swordPivot_.GetWorldMatrix();
            const float lowest = (std::min)(Matrix4x4::Transform(Vector3{ 0.0f, kBladeTip, 0.0f }, pivotWorld).y,
                                            Matrix4x4::Transform(Vector3{ 0.0f, kPommel, 0.0f }, pivotWorld).y);
            const float worldPerUnit = Vector3::Length(Matrix4x4::TransformNormal(Vector3{ 0.0f, 1.0f, 0.0f }, torso_.GetWorldMatrix()));
            const float floor = ground_.GetWorldPosition().y + 0.15f * worldPerUnit;
            if (worldPerUnit > 1e-6f && lowest < floor) hold.y += (floor - lowest) / worldPerUnit;
        }
        return hold;
    }

    // 肩から手の中心までを、上腕・前腕の 2 本で届かせる。
    //   肩は X (前後) → ArmRoll の Z (横) の 2 つの関節。ひじは X で前に曲がる
    void HunterPlayerController::SolveArm(int index, const Vector3& gripWorld, const Matrix4x4& worldToTorso) {
        Arm& arm = arms_[index];
        if (!arm.pitch) return;
        const Vector3 t = Matrix4x4::Transform(gripWorld, worldToTorso) - arm.shoulder.GetPosition();
        const float l1 = kUpperArm, l2 = kForearm;
        const float length = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z);
        const float d = (std::clamp)(length, std::fabs(l1 - l2) + 1e-3f, l1 + l2 - 1e-3f);
        const float elbow = kPi - std::acos((std::clamp)((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
        // 曲げた腕 (肩から手) が、真下から前へ何度傾くか
        const float beta = std::atan2(l2 * std::sin(elbow), l1 + l2 * std::cos(elbow));
        const float inv = length > 1e-6f ? 1.0f / length : 0.0f;
        const Vector3 dir{ t.x * inv, t.y * inv, t.z * inv };
        const float cb = std::cos(beta), sb = std::sin(beta);
        const float side = std::asin((std::clamp)(dir.x / (std::max)(cb, 1e-4f), -1.0f, 1.0f));     // 横 (Z 回転)
        const float k = cb * std::cos(side);
        const float pitch = std::atan2(dir.z, dir.y) - std::atan2(-sb, -k);                        // 前後 (X 回転)
        SetJoint(arm.pitch, { pitch * kRadToDeg, 0.0f, 0.0f });
        SetJoint(arm.roll, { 0.0f, 0.0f, side * kRadToDeg });
        SetJoint(arm.elbow, { elbow * kRadToDeg, 0.0f, 0.0f });
    }

    void HunterPlayerController::UpdateUI() {
        const bool spiritReady = gauge_ >= Hunter::kSpiritCost - 1e-4f;
        if (spiritGaugeMode_) {
            // 太刀の形のゲージ : 割合は UIGauge ("Hunter Spirit") が見る。2/3 に届いたら明るくする
            if (auto* image = FindComponent<UIImageComponent>(spiritFillObject_)) image->SetColor(spiritReady ? kSpiritGaugeReadyColor : kSpiritGaugeColor);
        } else {
            gaugeBar_.Set(gauge_);
            gaugeBar_.SetColor(spiritReady ? kGaugeReadyColor : kGaugeColor);
        }
        if (!enhancedGaugeMode_) enhancedBar_.Set(enhanced_ && enhancedDuration_ > 0.0f ? enhancedTime_ / enhancedDuration_ : 0.0f);
        if (staminaGaugeMode_) {
            // 画像のゲージ : 割合は UIGauge ("Hunter Stamina") が見る。ローリング 1 回分に足りないときだけ赤っぽくする
            if (auto* image = FindComponent<UIImageComponent>(staminaFillObject_)) image->SetColor(stamina_ >= rollStaminaCost_ ? kStaminaGaugeColor : kStaminaGaugeLowColor);
        } else {
            staminaBar_.Set(maxStamina_ > 0.0f ? stamina_ / maxStamina_ : 0.0f);
            staminaBar_.SetColor(stamina_ >= rollStaminaCost_ ? kStaminaColor : kStaminaLowColor);
        }
        if (enhancedFrameId_ != 0) {
            GameObject frame = owner.WithId(enhancedFrameId_);
            if (frame.IsActive() != enhanced_) frame.SetActive(enhanced_);
        }
    }

    // ============================================================
    // ボタンの説明 : 今の技から、Y / B / RT を押したら次に出る技の名前を出す (HunterCombo の NextMove と同じつながり)
    // ============================================================
    namespace {
        // 技の名前 (全角 4 文字にそろえる。UIText は真ん中に置くので、そろえないと文字数で左端がずれる)
        const char* ComboGuideName(Hunter::Move move) {
            switch (move) {
            case Hunter::Move::Vertical1:
            case Hunter::Move::Vertical2:  return "縦切り　";
            case Hunter::Move::Vertical3:  return "逆袈裟　";
            case Hunter::Move::Thrust:     return "突き　　";
            case Hunter::Move::Rising:     return "切り上げ";
            case Hunter::Move::SpiritBig:  return "強化一閃";
            case Hunter::Move::SpiritWeak: return "一閃　　";
            default:                       return "";
            }
        }
    }

    void HunterPlayerController::UpdateComboGuide(float dt) {
        if (comboGuideEvent_.empty()) return;
        // 技の途中ならその技からつながる技。締めの技の後は体勢を戻すまでつながらないので、最初の技を出す
        const bool chaining = state_ == State::Attack && !Hunter::GetMove(move_).finisher;
        const Move current = chaining ? move_ : Move::None;
        const Command commands[3] = { Command::Attack1, Command::Attack2, Command::Attack3 };
        static const char* const kSuffix[3] = { ".Y:", ".B:", ".RT:" };
        comboGuideResend_ -= dt;
        const bool resend = comboGuideResend_ <= 0.0f;     // UIText が後から出てきても文字が入るよう、ときどき出し直す
        if (resend) comboGuideResend_ = 1.0f;
        for (int i = 0; i < 3; ++i) {
            Move next = Hunter::NextMove(current, commands[i], gauge_, enhanced_);
            if (next == Move::None || std::string(ComboGuideName(next)).empty()) next = Hunter::NextMove(Move::None, commands[i], gauge_, enhanced_);
            const std::string text = ComboGuideName(next);
            if (!resend && text == comboGuideText_[i]) continue;
            comboGuideText_[i] = text;
            Raise(comboGuideEvent_ + kSuffix[i] + text);
        }
    }

    // ============================================================
    // 回復薬 (持っている数・回復量はスクリプトが決める)
    // ============================================================
    void HunterPlayerController::OnEvent(const std::string& name, GameObject) {
        if (name == "Player.Defeated") {
            if (state_ == State::Defeated) return;
            actionStartPose_ = pose_;
            defeatTime_ = 0.0f;
            state_ = State::Defeated;
            drinking_ = false;
            pendingUseItem_ = false;
            buffered_ = Command::None;
            combiner_.Clear();
            for (uint32_t id : { hitFrontId_, hitThrustId_, hitWideId_, hitHelmId_, hitSweepId_, hurtboxId_, hurtboxCrouchId_ }) {
                if (id != 0) owner.WithId(id).SetActive(false);
            }
            if (heldPotionId_ != 0) owner.WithId(heldPotionId_).SetActive(false);
            return;
        }
        if (name == "Quest.End") {
            questEnding_ = true;
            buffered_ = Command::None;
            combiner_.Clear();
            for (uint32_t id : { hitFrontId_, hitThrustId_, hitWideId_, hitHelmId_, hitSweepId_ }) {
                if (id != 0) owner.WithId(id).SetActive(false);
            }
            return;
        }
        // 回復薬を使う : 次の Update で、飲めるか確かめて答える (イベントを受けている途中では動かさない)
        if (name == "Hunter.UseItem" || name.rfind("Hunter.UseItem:", 0) == 0) {
            pendingUseItem_ = true;
            return;
        }
        // ロックオン : "Hunter.LockOn:<相手のオブジェクトの番号>"。0 なら解除
        static const std::string kLockOn = "Hunter.LockOn:";
        if (name.rfind(kLockOn, 0) == 0) {
            const uint32_t id = static_cast<uint32_t>(std::strtoul(name.c_str() + kLockOn.size(), nullptr, 10));
            if (id != lockTargetId_) lockTime_ = 0.0f;
            lockTargetId_ = id;
        }
    }

    bool HunterPlayerController::StartDrink() {
        if (!ready_ || !rigReady_ || drinking_) return false;
        // 地面で、何もしていないとき (歩いている・しゃがんでいるのはよい) だけ
        if ((state_ != State::Ground && state_ != State::Crouch) || !grounded_) return false;
        state_ = State::Ground;
        drinking_ = true;
        drinkTime_ = 0.0f;
        drinkGulped_ = false;
        buffered_ = Command::None;
        combiner_.Clear();
        return true;
    }

    void HunterPlayerController::UpdateDrink(float dt) {
        drinkTime_ += dt;
        const float scale = (std::max)(drinkDuration_ / kDrinkBase, 0.05f);
        if (!drinkGulped_ && drinkTime_ >= kDrinkGulp * scale) {
            drinkGulped_ = true;
            Raise("Hunter.ItemDrink");          // スクリプトがここで回復させる
        }
        if (drinkTime_ >= drinkDuration_) {
            drinking_ = false;
            drinkTime_ = 0.0f;
            if (heldPotionId_ != 0) owner.WithId(heldPotionId_).SetActive(false);
            Raise("Hunter.ItemEnd");
        }
    }

    void HunterPlayerController::CancelDrink() {
        if (!drinking_) return;
        drinking_ = false;
        drinkTime_ = 0.0f;
        if (heldPotionId_ != 0) owner.WithId(heldPotionId_).SetActive(false);
        Raise("Hunter.ItemCancel");
    }

    // 飲む動きの t 秒の姿 (mouth : 口の位置。胴体の空間)
    //   刀の持ち手から左手を離す → 腰の袋 (瓶を取り出す) → 前を通って口元へ → 瓶を傾けながら飲む → 袋へしまう → 刀を持ち直す
    HunterPlayerController::DrinkFrame HunterPlayerController::SampleDrink(float t, const Vector3& mouth) const {
        DrinkFrame f;
        const float scale = (std::max)(drinkDuration_ / kDrinkBase, 0.05f);
        const float u = t / scale;
        // 口元のどこに手を置くか : 口から見て、下に angle 度・前へ distance (瓶の口が唇に付くくらい)
        auto nearMouth = [&mouth](float angle, float distance) {
            const float r = angle * (kPi / 180.0f);
            return Vector3{ mouth.x + 0.12f, mouth.y - std::sin(r) * distance, mouth.z - std::cos(r) * distance };
        };
        const Vector3 sip = nearMouth(55.0f, 0.48f);       // 口に着いたところ (瓶はまだ少し立っている)
        const Vector3 gulp = nearMouth(18.0f, 0.36f);      // 飲み終わり (瓶を大きく傾けている)
        auto lerp = [](const Vector3& a, const Vector3& b, float s) { return a + (b - a) * s; };
        // 手を刀から離している割合
        if (u < kDrinkGrab) f.weight = Smooth01(u / kDrinkGrab);
        else if (u < kDrinkRelease) f.weight = 1.0f;
        else f.weight = 1.0f - Smooth01((u - kDrinkRelease) / (kDrinkBase - kDrinkRelease));
        // 左手の位置と、瓶を口へ向ける割合
        float aim = 0.0f;
        if (u < kDrinkGrab) {
            f.hand = kPouch;
        } else if (u < kDrinkLift) {
            const float s = Smooth01((u - kDrinkGrab) / (kDrinkLift - kDrinkGrab));
            f.hand = lerp(kPouch, sip, s) + Vector3{ 0.0f, 0.0f, -0.35f * std::sin(kPi * s) };     // 体の前を通って持ち上げる
            aim = s;
        } else if (u < kDrinkFinish) {
            const float s = Smooth01((u - kDrinkLift) / (kDrinkFinish - kDrinkLift));
            f.hand = lerp(sip, gulp, s);
            aim = 1.0f;
        } else if (u < kDrinkRelease) {
            const float s = Smooth01((u - kDrinkFinish) / (kDrinkRelease - kDrinkFinish));
            f.hand = lerp(gulp, kPouch, s) + Vector3{ 0.0f, 0.0f, -0.25f * std::sin(kPi * s) };
            aim = 1.0f - s;
        } else {
            f.hand = kPouch;
        }
        // 瓶の傾き : 瓶の上 (+Y) が手から口へ向くように X で回す (0 = まっすぐ立てる)
        const Vector3 toMouth = mouth - f.hand;
        const float pointAtMouth = std::atan2(toMouth.z, toMouth.y) * kRadToDeg;
        f.tilt = pointAtMouth * aim;
        f.potion = u >= kDrinkGrab && u < kDrinkStow;
        // 顔を上げてのけぞる (口元に着く少し前から、飲み終わるまで)
        f.headWeight = Smooth01((u - (kDrinkLift - 0.2f)) / 0.3f) * (1.0f - Smooth01((u - kDrinkFinish) / 0.25f));
        f.head = 24.0f;
        f.lean = 2.0f;
        return f;
    }

    // ============================================================
    // ロックオン
    // ============================================================
    bool HunterPlayerController::LockTargetX(float& outX) const {
        if (lockTargetId_ == 0) return false;
        const GameObject target = owner.WithId(lockTargetId_);
        if (!target.IsValid() || !target.IsActiveInHierarchy()) return false;
        outX = target.GetWorldPosition().x;
        return true;
    }

    void HunterPlayerController::UpdateLockOn(float dt) {
        GameObject marker = lockMarkerId_ != 0 ? owner.WithId(lockMarkerId_) : GameObject{};
        auto hideMarker = [&marker]() { if (marker.IsValid() && marker.IsActive()) marker.SetActive(false); };
        if (lockTargetId_ == 0) { hideMarker(); return; }
        const GameObject target = owner.WithId(lockTargetId_);
        if (!target.IsValid() || !target.IsActiveInHierarchy()) {
            // 相手が倒れた / 消えた : 解除してスクリプトに知らせる
            lockTargetId_ = 0;
            hideMarker();
            Raise("Hunter.LockLost");
            return;
        }
        lockTime_ += dt;
        if (!marker.IsValid()) return;
        // 照準 : 相手の体の真ん中に重ねる。出た瞬間は大きく、くるくる回りながら少し脈打つ
        GameObject cameraObject = owner.WithId(cameraId_);
        Vector2 screen{};
        const Vector3 world = target.GetWorldPosition() + Vector3{ 0.0f, 0.2f, -0.6f };
        if (!WorldToUI(cameraObject, FindComponent<CameraComponent>(cameraObject), world, screen)) { hideMarker(); return; }
        if (!marker.IsActive()) marker.SetActive(true);
        marker.SetWorldPosition(Vector3{ screen.x, screen.y, 0.0f });
        const float intro = 1.0f + 0.8f * (1.0f - Smooth01(lockTime_ / 0.18f));
        const float pulse = 1.0f + 0.06f * std::sin(lockTime_ * 5.0f);
        marker.SetScale(Vector3{ intro * pulse, intro * pulse, 1.0f });
        marker.SetRotation(Vector3{ 0.0f, 0.0f, lockTime_ * 40.0f });
    }

    // ============================================================
    // 移動と壁・床 (Action2DPlayerController と同じ方法)
    // ============================================================
    bool HunterPlayerController::IsBlocked(const Vector3& position) const {
        return useSceneColliders_ && events && events->OverlapSolid(position, bodyHalfExtents_, owner.GetId());
    }

    bool HunterPlayerController::MoveAxis(Vector3& position, int axis, float amount) const {
        if (std::fabs(amount) < 1e-7f) return false;
        auto offset = [axis](Vector3 p, float a) {
            if (axis == 0) p.x += a; else if (axis == 1) p.y += a; else p.z += a;
            return p;
        };
        if (!IsBlocked(offset(position, amount))) { position = offset(position, amount); return false; }
        float freeAmount = 0.0f, blockedAmount = amount;
        for (int i = 0; i < 10; ++i) {
            const float test = (freeAmount + blockedAmount) * 0.5f;
            if (IsBlocked(offset(position, test))) blockedAmount = test; else freeAmount = test;
        }
        position = offset(position, freeAmount);
        return true;
    }

    float HunterPlayerController::MoveX(float amount) {
        Vector3 position = owner.GetWorldPosition();
        const float before = position.x;
        MoveAxis(position, 0, amount);
        // ステージの外へは出ない
        if (stageMaxX_ > stageMinX_) position.x = (std::clamp)(position.x, stageMinX_, stageMaxX_);
        owner.SetWorldPosition(position);
        return position.x - before;
    }

    void HunterPlayerController::Reflect(PropertyVisitor& v) {
        v.ObjectRef("hurtbox", hurtboxId_);
        v.ObjectRef("hurtboxCrouch", hurtboxCrouchId_);
        v.ObjectRef("hitFront", hitFrontId_);
        v.ObjectRef("hitThrust", hitThrustId_);
        v.ObjectRef("hitWide", hitWideId_);
        v.ObjectRef("hitHelm", hitHelmId_);
        v.ObjectRef("hitSweep", hitSweepId_);
        v.ObjectRef("gaugeFill", gaugeFillId_);
        v.ObjectRef("enhancedFrame", enhancedFrameId_);
        v.ObjectRef("enhancedTimeFill", enhancedTimeFillId_);
        v.ObjectRef("staminaFill", staminaFillId_);
        v.ObjectRef("hitSpark", hitSparkId_);
        v.ObjectRef("hitFlash", hitFlashId_);
        v.ObjectRef("hitEffect", hitEffectId_);
        v.ObjectRef("helmSlashEffect", helmSlashEffectId_);
        v.ObjectRef("damageText", damageTextId_);
        v.ObjectRef("camera", cameraId_);
        v.ObjectRef("heldPotion", heldPotionId_);
        v.ObjectRef("lockMarker", lockMarkerId_);
        v.Key("leftKey", leftKey_);
        v.Key("rightKey", rightKey_);
        v.Key("rollKey", rollKey_);
        v.Key("attack1Key", attack1Key_);
        v.Key("attack2Key", attack2Key_);
        v.Key("attack3Key", attack3Key_);
        v.Bool("useGamePad", useGamePad_);
        v.Float("simultaneousWindow", simultaneousWindow_, 0.005f);
        v.Float("inputBuffer", inputBuffer_, 0.01f);
        v.Float("moveSpeed", moveSpeed_, 0.1f);
        v.Float("gravity", gravity_, 0.1f);
        v.Vec3("bodyHalfExtents", bodyHalfExtents_, 0.05f);
        v.Bool("useSceneColliders", useSceneColliders_);
        v.Float("rollDistance", rollDistance_, 0.05f);
        v.Float("rollDuration", rollDuration_, 0.01f);
        v.Float("helmLeapSpeed", helmLeapSpeed_, 0.1f);
        v.Float("evadeLead", evadeLead_, 0.01f);
        v.Float("stageMinX", stageMinX_, 0.1f);
        v.Float("stageMaxX", stageMaxX_, 0.1f);
        v.Float("knockbackSpeed", knockbackSpeed_, 0.1f);
        v.Float("knockbackUp", knockbackUp_, 0.1f);
        v.Float("knockDownTime", knockDownTime_, 0.01f);
        v.Float("maxStamina", maxStamina_, 1.0f);
        v.Float("rollStaminaCost", rollStaminaCost_, 0.5f);
        v.Float("staminaRegen", staminaRegen_, 0.5f);
        v.Float("staminaRegenDelay", staminaRegenDelay_, 0.01f);
        v.Float("attackSpeed", attackSpeed_, 0.01f);
        v.Float("attackScale", attackScale_, 0.05f);
        v.Float("enhancedDamageScale", enhancedDamageScale_, 0.05f);
        v.Float("enhancedDuration", enhancedDuration_, 0.5f);
        v.Float("startGauge", startGauge_, 0.01f);
        v.Float("verticalStepForward", verticalStepForward_, 0.05f);
        v.Float("verticalStepNeutral", verticalStepNeutral_, 0.01f);
        v.Float("drinkDuration", drinkDuration_, 0.05f);
        v.Float("drinkMoveScale", drinkMoveScale_, 0.01f);
        v.Float("potionScale", potionScale_, 0.01f);
        v.String("comboGuideEvent", comboGuideEvent_);
    }

    // ============================================================
    // HunterBlade
    // ============================================================
    void HunterBlade::OnTriggerEnter(GameObject other) {
        if (!targetTag_.empty() && other.GetTag() != targetTag_) return;
        if (!events) return;
        uint32_t id = owner.GetParentId();
        for (int guard = 0; guard < 16 && id != 0; ++guard) {
            if (const auto* components = events->GetComponents(id)) {
                for (Component* c : *components) {
                    if (auto* hunter = dynamic_cast<HunterPlayerController*>(c)) { hunter->OnBladeHit(owner, other); return; }
                }
            }
            id = owner.WithId(id).GetParentId();
        }
    }

} // namespace EGGEngine
