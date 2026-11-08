#pragma once
// ============================================================
// パーティクルのコンポーネント
//
//   ParticleEmitter : パーティクルを出す (エミッター)。オブジェクトの位置・向きから出る
//                     shape = Mesh なら、モデルの面の上から出る (モデルの形が光の粒になる。面の向きに飛ばせる)
//   ParticleField   : 範囲 (箱) の中のパーティクルに力を加える (フィールド)。オブジェクトの位置・回転・拡大率で箱が決まる
//
//   ・動かすのは SceneObjectManager の中の ParticleSystem。編集中も「Particles」ウィンドウでプレビュー再生できる
//   ・フィールドの範囲は、エディタでは白い立方体で表示され、種類ごとに流れる線のエフェクトが出る
//     (Acceleration = 風のように白い線が流れる / Attract・Repel = 中心へ / 外へ / Vortex = 渦 / Drag = 減速 / Turbulence = うねり)
//   ・コードから : emitter->Burst(30); emitter->Stop(); field->SetEnabled(false); など
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    // ---- エミッターの設定 ----
    struct ParticleEmitterSettings {
        std::string texture = "resources/circle.png";   // 見た目 (空なら白い四角)
        int maxParticles = 256;             // 同時に出せる最大数
        bool playOnStart = true;            // Play を始めたら出し始める
        bool loop = true;                   // ずっと出し続ける (false なら duration 秒で止まる)
        float duration = 5.0f;
        float rate = 20.0f;                 // 1 秒に出す数
        int burst = 0;                      // 出し始めに一度に出す数
        std::string shape = "Point";        // 出る場所 : Point / Box / Sphere / Circle / Mesh
        Vector3 shapeSize{ 1.0f, 1.0f, 1.0f };   // Box : 大きさ、Sphere / Circle : X が直径
        float radiusThickness = 1.0f;       // Sphere / Circle : 出る所の厚み (1 = 中まで全部、0 = 縁だけ。輪・殻にするとき)
        std::string meshModel;              // Mesh : 出す面のモデル (空ならこのオブジェクトのモデル)。オブジェクトの拡大率・回転も掛かる
        float normalDirection = 1.0f;       // Mesh : 飛ぶ向き。0 = direction の向き、1 = 面の向き (外側)
        Vector3 direction{ 0.0f, 1.0f, 0.0f };   // 飛ぶ向き (オブジェクトの向きに合わせて回る)
        float spread = 25.0f;               // 向きのばらつき (度。180 で全方向)
        float speedMin = 1.0f, speedMax = 2.0f;
        float lifeMin = 1.0f, lifeMax = 2.0f;   // 寿命 (秒)
        float sizeStart = 0.3f, sizeEnd = 0.1f; // 大きさ (出たとき → 消えるとき)
        float sizeRandom = 0.2f;            // 大きさのばらつき (0 〜 1)
        Vector4 colorStart{ 1.0f, 1.0f, 1.0f, 1.0f };
        Vector4 colorEnd{ 1.0f, 1.0f, 1.0f, 0.0f };
        float intensity = 1.0f;             // 明るさの倍率。1 より大きいと、ポストプロセスのブルームで光がにじむ
        float twinkle = 0.0f;               // またたき (0 〜 1)。粒ごとにばらばらに明るさと大きさが揺れる
        float twinkleSpeed = 6.0f;          // またたきの速さ (1 秒に何回くらい)
        std::string blend = "Additive";     // 色の重ね方 : Additive (加算。光る粒) / Alpha (通常の半透明。暗い色の煙など。加算だと黒は見えない)
        bool alphaFromBrightness = false;   // テクスチャの明るさを透明度に使う (黒背景に白い丸など、透明度の無い画像を Alpha で描くとき。
                                            //   色はテクスチャではなく colorStart / colorEnd そのものになる)
        Vector3 gravity{ 0.0f, 0.0f, 0.0f };    // いつもかかる加速度
        float drag = 0.0f;                  // 空気抵抗 (大きいほどすぐ止まる)
        float spinMin = 0.0f, spinMax = 0.0f;   // 回転の速さ (度 / 秒)
        bool worldSpace = true;             // true : 出た後はエミッターが動いても置いていかれる
        bool useFields = true;              // フィールドの影響を受ける
        std::string fieldGroup;             // 空なら全部のフィールド。名前を入れると、同じ group のフィールドだけ受ける
    };

    // ---- フィールドの設定 ----
    struct ParticleFieldSettings {
        std::string type = "Acceleration";  // Acceleration / Attract / Repel / Vortex / Drag / Turbulence
        Vector3 size{ 2.0f, 2.0f, 2.0f };   // 範囲の箱の大きさ (オブジェクトの拡大率も掛かる)
        Vector3 direction{ -1.0f, 0.0f, 0.0f };  // Acceleration : 力の向き / Vortex : 渦の軸
        float strength = 4.0f;              // 強さ (加速度。Drag は減速の強さ)
        bool localSpace = true;             // true : direction がオブジェクトの回転に合わせて回る
        float vortexPull = 0.0f;            // Vortex : 中心へ吸い込む強さ
        float frequency = 1.0f;             // Turbulence : うねりの細かさ
        float falloff = 0.0f;               // 0 〜 1 : 箱の縁に近いほど弱くする幅 (0 = 箱の中はどこでも同じ)
        std::string group;                  // 空なら全部のエミッターに効く
        bool showEffect = true;             // エディタで流れる線を出す
    };

    const std::vector<std::string>& ParticleEmitterShapes();
    const std::vector<std::string>& ParticleFieldTypes();
    const std::vector<std::string>& ParticleBlendModes();   // Additive / Alpha
    void ReflectEmitterSettings(PropertyVisitor& v, ParticleEmitterSettings& s);
    void ReflectFieldSettings(PropertyVisitor& v, ParticleFieldSettings& s);

    class ParticleEmitterComponent final : public Component {
    public:
        void Start() override { emitting_ = settings_.playOnStart; restartRequested_ = true; }
        void Reflect(PropertyVisitor& v) override { ReflectEmitterSettings(v, settings_); }

        ParticleEmitterSettings& Settings() { return settings_; }
        const ParticleEmitterSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void Play() { emitting_ = true; restartRequested_ = true; }   // 最初から出し直す
        void Stop() { emitting_ = false; }                              // 出すのをやめる (出ている物はそのまま消えていく)
        void Clear() { clearRequested_ = true; }                         // 出ている物を全部消す
        void Burst(int count) { pendingBurst_ += count > 0 ? count : 0; }
        bool IsEmitting() const { return emitting_; }

        // ---- ParticleSystem が使う ----
        int TakeBurst() { const int b = pendingBurst_; pendingBurst_ = 0; return b; }
        bool TakeRestart() { const bool r = restartRequested_; restartRequested_ = false; return r; }
        bool TakeClear() { const bool c = clearRequested_; clearRequested_ = false; return c; }

    private:
        ParticleEmitterSettings settings_;
        bool emitting_ = true;
        bool restartRequested_ = false;
        bool clearRequested_ = false;
        int pendingBurst_ = 0;
    };

    class ParticleFieldComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectFieldSettings(v, settings_); }

        ParticleFieldSettings& Settings() { return settings_; }
        const ParticleFieldSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void SetEnabled(bool enabled) { enabled_ = enabled; }
        bool IsEnabled() const { return enabled_; }

    private:
        ParticleFieldSettings settings_;
        bool enabled_ = true;
    };

} // namespace EGGEngine
