#pragma once
// ============================================================
// 水のコンポーネント
//
//   WaterVolume : 水で埋まった箱 (AABB)。箱の上の面が水面になる。海・湖・池・川の淀みなどに使う
//     ・箱 : オブジェクトの位置が箱の真ん中、size が大きさ (オブジェクトの拡大も掛かる。回転は使わない = 軸に沿った箱)
//     ・波 : 大きなうねり (Gerstner 波を 4 つ重ねる。頂点を動かす) + 細かいさざ波 (ピクセルごとの法線)。
//            waveHeight / waveLength / waveSpeed / windDirection / choppiness で、凪いだ湖から荒れた海まで
//     ・歩いた跡の波 : 水面を横切って動く物 (コライダーのある物) の所の水を押して、輪と V 字の引き波を作る。
//            カメラ (または rippleCenter の物) のまわり rippleArea の範囲だけ計算する (CPU で波の方程式を解く)
//     ・見た目 : 浅い所は底が透けて、深い所ほど deepColor になる (シーンの奥行きから水の厚さを測る)。
//            空 (環境マップ) と太陽が映り、岸 (水が浅い所) と波の山に泡が出る。Rain が降っていれば波紋も出る
//     ・しぶき : 物が水面に落ちた瞬間、大きさ (コライダーの幅) と速さから、粒の数・飛ぶ高さ・広がりを決めて飛ばす。
//            王冠のように輪から飛び出し、速く落ちた物は真ん中から水柱も上がる。水面も強く押して、大きな輪の波になる。
//            水の中を歩いている物の前からは、速さに合わせて小さなしぶきが出続ける (walkSplash)
//     ・水の中の物は、水面の下に沈んで見えるだけ (水中から見た表現は、まだ無い)
// ============================================================
#include <string>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    struct WaterSettings {
        bool enabled = true;
        Vector3 size{ 20.0f, 4.0f, 20.0f };             // 箱の大きさ (m)。上の面が水面
        int gridResolution = 128;                       // 水面の細かさ (1 辺のマスの数。大きな海は 256〜512)
        // ---- 波 ----
        float waveHeight = 0.15f;                       // うねりの高さ (m)
        float waveLength = 6.0f;                        // 一番長いうねりの波長 (m)
        float waveSpeed = 1.0f;                         // 波の速さの倍率 (1 = 本物の深い水と同じ速さ)
        float windDirection = 30.0f;                    // 波の進む向き (度。0 = +X、90 = +Z)
        float choppiness = 0.5f;                        // 0〜1 : 波の山のとがり方
        float detailStrength = 1.0f;                    // 細かいさざ波の強さ
        float edgeFade = 1.0f;                          // 箱のふちから、これだけの距離でうねりを 0 にする (m)
        // ---- 見た目 ----
        Vector4 shallowColor{ 0.1f, 0.45f, 0.45f, 1.0f };   // 浅い所の水の色
        Vector4 deepColor{ 0.01f, 0.08f, 0.13f, 1.0f };     // 深い所の水の色
        float clarity = 2.5f;                           // 透明度 : この深さ (m) でほとんど底が見えなくなる
        float roughness = 0.04f;                        // 水面の粗さ (大きいほど映り込みがぼやける)
        float reflection = 1.0f;                        // 空の映り込みの強さ
        Vector4 skyColor{ 0.55f, 0.65f, 0.75f, 1.0f };      // 環境マップが無いときに映す空の色
        Vector4 foamColor{ 0.9f, 0.95f, 1.0f, 1.0f };       // 泡の色
        float shoreFoam = 0.35f;                        // 岸の泡の幅 (水の厚さ m)
        float crestFoam = 0.3f;                         // 0〜1 : 波の山の泡
        // ---- 歩いた跡の波 ----
        bool interactive = true;
        std::string interactTag;                        // この tag の物だけ波を作る (空 = コライダーのある物全部)
        uint32_t rippleCenter = 0;                      // この物のまわりで計算する (0 = カメラのまわり)
        float rippleArea = 16.0f;                       // 計算する範囲の 1 辺 (m)
        int rippleResolution = 128;                     // 計算するマスの数 (1 辺)
        float rippleStrength = 1.0f;                    // 押す強さ
        float rippleSpeed = 1.5f;                       // 波が広がる速さ (m/秒)
        float rippleDecay = 1.2f;                       // 消えていく速さ (大きいほど早く消える)
        // ---- しぶき ----
        bool splashes = true;
        float splashStrength = 1.0f;                    // 飛ぶ高さ・粒の数の倍率
        float splashSize = 0.035f;                      // 粒の大きさ (m)
        Vector4 splashColor{ 0.85f, 0.92f, 1.0f, 0.85f };  // 粒の色 (a = 濃さ)
        float walkSplash = 1.0f;                        // 水の中を歩いたときのしぶきの多さ (0 で出さない)
    };

    void ReflectWaterSettings(PropertyVisitor& v, WaterSettings& s);
    WaterSettings ReadWaterSettings(const nlohmann::json& params);

    class WaterVolumeComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectWaterSettings(v, settings_); }

        WaterSettings& Settings() { return settings_; }
        const WaterSettings& Settings() const { return settings_; }

        void SetEnabled(bool enabled) { settings_.enabled = enabled; }
        bool IsEnabled() const { return settings_.enabled; }

    private:
        WaterSettings settings_;
    };

} // namespace EGGEngine
