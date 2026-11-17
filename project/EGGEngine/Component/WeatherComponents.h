#pragma once
// ============================================================
// 天気のコンポーネント
//
//   Rain : 雨を降らせて、シーンの物を濡らす (どのオブジェクトに付けてもよい。エンプティがおすすめ)
//     ・雨粒 : カメラのまわりの箱 (areaSize) に降る (followCamera をオフにすると、このオブジェクトの位置の箱)。
//              雨粒の動きは GPU だけで計算する (RainRenderer) ので、数を増やしても CPU は重くならない
//     ・濡れ : 降っている間、少しずつ濡れていく (wetSpeed)。止むと少しずつ乾く (drySpeed)。
//              上を向いた面ほど濡れて、色が暗く (darkening)、ツルツル (光をよく映す) になる
//     ・波紋 : 水たまり (Puddle) と濡れた平らな所に、雨粒が落ちた輪が広がる (ripples / rippleSize)
//     ・きれいに見えるのは Material (PBR) が付いた物 (環境の空が映る)。付いていない物は reflectionColor を映す
//     ・編集中も降る (Play しなくても見た目を確かめられる)。編集中は濡れ具合をすぐに最大にする
//     ・シーンに 2 つ以上あると、雨粒は全部降り、濡れの値は上の (先に見つかった) 物を使う
//     ・スクリプトから : #include "EGGEngine/Rain.as" → Rain rain(gameObject); rain.intensity = 0.3f;
//
//   Puddle : 水たまり (雨とは別に、1 つずつ手で置く)
//     ・形 : 制御点 (points。オブジェクトのローカルの XZ) をなめらかにつないだ輪。最初は 4 点で円。点は足せる
//            Game View で点の丸をクリック → ギズモで動かす。Inspector の一覧で足す・消す・数値で動かす
//            オブジェクトの拡大・回転でも形が変わる (Scale で大きさを変えられる)
//     ・描き方 : 水たまりの面から上下 heightRange までの、上を向いた面 (地形) に貼るように描く (デカール)。
//                なので地形の凹凸にそのまま沿う。立っている物の横の面には貼らない
//     ・地形に合わせる : ground に地形のオブジェクトを入れて「地形に合わせる」を押すと、
//                        その地形の子にして、真下の地形の面まで下ろす (alignToSlope なら坂の向きにも傾ける)
//     ・雨が降っていなくても水たまりは残る。Rain が降っている間は、中に波紋が出る (ripples)
//     ・一度に描けるのは、カメラに近い 16 個まで
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

namespace EGGEngine {

    struct RainSettings {
        bool enabled = true;
        float intensity = 1.0f;                         // 0〜1 : 雨の強さ (雨粒の数・波紋の数。0 なら止む)
        // ---- 雨粒 ----
        int maxDrops = 6000;                            // intensity が 1 のときの雨粒の数
        bool followCamera = true;                       // 雨の箱をカメラに付いていかせる (オフ : このオブジェクトの位置)
        Vector3 areaSize{ 24.0f, 14.0f, 24.0f };        // 雨の箱の大きさ (幅・高さ・奥行き、m)
        float fallSpeed = 9.0f;                         // 落ちる速さ (m/秒)
        Vector3 wind{ 0.8f, 0.0f, 0.3f };               // 風 (m/秒。y は使わない)
        float dropLength = 0.45f;                       // 雨粒の線の長さ (m)
        float dropWidth = 0.012f;                       // 雨粒の線の太さ (m)
        Vector4 color{ 0.75f, 0.8f, 0.88f, 0.35f };     // 雨粒の色 (a = 濃さ)
        float brightness = 1.0f;                        // 雨粒の明るさ (ポストプロセスの HDR では 1 より大きいと光る)
        float nearFade = 0.6f;                          // カメラにこれより近い雨粒は薄くする (m)
        // ---- 濡れ ----
        float wetness = 1.0f;                           // 0〜1 : 降り続けたときの濡れ具合
        float wetSpeed = 0.15f;                         // 濡れていく速さ (1 秒あたり。0.15 で約 7 秒で最大)
        float drySpeed = 0.04f;                         // 乾く速さ (1 秒あたり)
        float darkening = 0.45f;                        // 0〜1 : 濡れて暗くなる量
        float ripples = 1.0f;                           // 波紋の強さ
        float rippleSize = 0.35f;                       // 波紋 1 つの大きさ (m)
        Vector4 reflectionColor{ 0.45f, 0.5f, 0.55f, 1.0f };   // Material が無い物に映す空の色 (a = 強さ)
    };

    void ReflectRainSettings(PropertyVisitor& v, RainSettings& s);
    RainSettings ReadRainSettings(const nlohmann::json& params);

    class RainComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectRainSettings(v, settings_); }

        RainSettings& Settings() { return settings_; }
        const RainSettings& Settings() const { return settings_; }

        // ---- コードから ----
        void SetIntensity(float intensity) { settings_.intensity = intensity; }
        void SetEnabled(bool enabled) { settings_.enabled = enabled; }
        bool IsEnabled() const { return settings_.enabled; }

    private:
        RainSettings settings_;
    };

    struct PuddleSettings {
        bool enabled = true;
        nlohmann::json points = nlohmann::json::array({   // 形の制御点 (ローカル。y は使わない)。最初は半径 1 の円
            nlohmann::json::array({ 1.0f, 0.0f, 0.0f }), nlohmann::json::array({ 0.0f, 0.0f, 1.0f }),
            nlohmann::json::array({ -1.0f, 0.0f, 0.0f }), nlohmann::json::array({ 0.0f, 0.0f, -1.0f }) });
        float edgeSoftness = 0.08f;                     // ふちのぼかし (ローカルの長さ)
        float rimWidth = 0.25f;                         // まわりの湿った輪の幅 (ローカルの長さ)
        float heightRange = 0.3f;                       // 水たまりの面から上下これだけの面に貼る (m)
        float darkening = 0.65f;                        // 0〜1 : 水の下の色が暗くなる量
        Vector4 waterColor{ 0.3f, 0.27f, 0.22f, 0.25f };   // 水の色 (a = 濁り。0 で透明な水)
        float ripples = 1.0f;                           // 雨 (Rain) が降っているときの波紋の強さ
        uint32_t ground = 0;                            // 合わせる地形 (「地形に合わせる」で、この子にして面まで下ろす)
        bool alignToSlope = false;                      // 「地形に合わせる」で、地形の坂の向きにも傾ける
    };

    void ReflectPuddleSettings(PropertyVisitor& v, PuddleSettings& s);
    PuddleSettings ReadPuddleSettings(const nlohmann::json& params);

    // 水たまりの形の計算 (エンジン・エディタで共通)
    namespace PuddleShape {
        // 制御点 (json の [[x,y,z], ...]) → ローカルの XZ の点 (x, z)
        std::vector<Vector3> ReadPoints(const nlohmann::json& j);
        nlohmann::json WritePoints(const std::vector<Vector3>& points);
        // 制御点をなめらかにつないだ輪 (閉じた Catmull-Rom) を count 個の点にする (y は 0)。点が 3 個未満なら空
        std::vector<Vector3> SampleOutline(const std::vector<Vector3>& points, int count);
    }

    class PuddleComponent final : public Component {
    public:
        void Reflect(PropertyVisitor& v) override { ReflectPuddleSettings(v, settings_); }

        PuddleSettings& Settings() { return settings_; }
        const PuddleSettings& Settings() const { return settings_; }

        void SetEnabled(bool enabled) { settings_.enabled = enabled; }
        bool IsEnabled() const { return settings_.enabled; }

    private:
        PuddleSettings settings_;
    };

} // namespace EGGEngine
