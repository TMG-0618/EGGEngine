#pragma once
// ============================================================
// UINeonLine : ネオンのように光る線の UI (描くのは EGGEngine/UI/UINeonLine と、そのシェーダー)
//
//   mode
//     Heartbeat : 心電図。ピコン、ピコンと拍が右から左へ流れていく。
//                 max / data (UIGauge と同じ名前の値。例 : "Monster HP") の割合で、拍の強さ (山の高さ) が弱まっていく。
//                 0 になったら (倒したら) 平らな線になる (flatlineAtZero)
//     Points    : コードで渡した点を結ぶ。UINeonLineComponent::SetPoints("名前", 点) で渡し、pointsName にその名前を書く
//                 (点は x = 0 〜 1 (左 → 右)、y = -1 〜 1 (下 → 上) で、大きさ width x height に合わせて広げる)
//
//   見た目
//     width / height : 線を描く範囲 (ピクセル。オブジェクトの位置が中心)
//     coreColor / coreWidth : 芯の色 (a = 強さ) と太さ。glowColor / glowWidth : 周りににじむ光の色 (a = 強さ) と広がり
//     fadeLeft / fadeRight : 両端をだんだん薄くする幅 (ピクセル)。headRadius / headBoost : 一番新しい所 (右端) を光らせる
//     additive : 加算で重ねる (暗い所でネオンのように光る)。オフなら半透明で重ねる
//
//   心電図 (Heartbeat) の設定
//     bpm / weakBpm   : 1 分間の拍の数 (体力が満タンのとき / 0 に近いとき。間はなめらかに変わる)
//     sweepTime       : 範囲の左端から右端までに入る時間 (秒)。大きいほど拍が詰まって見える
//     amplitude       : 山の高さ (height の半分に対する割合)。minAmplitude : 体力が 0 に近いときの割合
//     smoothSpeed     : 体力が変わったとき、強さが追いつく速さ (1 秒あたりの割合)
//     preview         : 値が見つからないとき (エディタで編集中など) に使う割合
// ============================================================
#include <deque>
#include <string>
#include <vector>

#include "EGGEngine/Component/Component.h"
#include "EGGEngine/UI/UINeonLine.h"

namespace EGGEngine {

    class UINeonLineComponent final : public Component {
    public:
        // 心電図の、今までの拍 (描く側の SceneObjectManager が、オブジェクトごとに持つ)
        struct Beat {
            float start = 0.0f;         // 拍が始まった時刻
            float amplitude = 1.0f;     // その拍の強さ (0 〜 1)
        };
        struct HeartbeatState {
            bool started = false;
            float time = 0.0f;
            float nextBeat = 0.0f;
            float shownRatio = 1.0f;    // 表示に使う割合 (smoothSpeed で追いつく)
            uint32_t beatCount = 0;
            std::deque<Beat> beats;
        };

        void Reflect(PropertyVisitor& v) override;
        bool RunsWhenPaused() const override { return true; }

        // 描く内容を作る。center / scale は画面の位置 (基準解像度のピクセル) と拡大率。dt = 前のフレームからの秒数
        void BuildDrawParams(HeartbeatState& state, float dt, const Vector2& center, const Vector2& scale, UINeonLine::DrawParams& out) const;

        // max / data の割合 (見つからなければ preview)
        float GetRatio() const;

        // mode = Points 用 : 名前に点を渡す (x = 0 〜 1、y = -1 〜 1)。空を渡すと消える
        static void SetPoints(const std::string& name, const std::vector<Vector2>& points);

    private:
        void BuildHeartbeat(HeartbeatState& state, float dt, float width, float height, std::vector<Vector2>& points) const;

        std::string mode_ = "Heartbeat";
        float width_ = 180.0f;
        float height_ = 44.0f;
        Vector4 coreColor_{ 0.85f, 1.0f, 1.0f, 1.0f };
        float coreWidth_ = 2.2f;
        Vector4 glowColor_{ 0.15f, 0.75f, 1.0f, 0.9f };
        float glowWidth_ = 5.0f;
        float fadeLeft_ = 48.0f;
        float fadeRight_ = 4.0f;
        float headRadius_ = 6.0f;
        float headBoost_ = 0.9f;
        float opacity_ = 1.0f;
        bool additive_ = true;

        std::string maxName_ = "Monster HP";
        std::string dataName_ = "Monster HP";
        float preview_ = 1.0f;
        float bpm_ = 72.0f;
        float weakBpm_ = 56.0f;
        float sweepTime_ = 2.4f;
        float amplitude_ = 0.9f;
        float minAmplitude_ = 0.12f;
        float smoothSpeed_ = 1.5f;
        bool flatlineAtZero_ = true;

        std::string pointsName_;
    };

    void RegisterNeonLineComponents();

} // namespace EGGEngine
