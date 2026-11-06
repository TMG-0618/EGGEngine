#pragma once
// ============================================================
// Voxelize : モデルを、立方体のドット (ボクセル) の集まりにして描く (Unrailed のような見た目)
//
//   ・モデルの中を voxelSize の格子で切り分け、1 つの格子をモデルが threshold 以上埋めていれば、その格子に立方体を出す
//   ・色は、その格子の近くの面の色。ライト・影は立方体の面ごとに当たる
//   ・格子はオブジェクトと一緒に動く・回る (モデルの中の長さ。オブジェクトを拡大するとドットも大きくなる)
//   ・作り直しは設定を変えたときだけ (エディタでいじっている間は、手を止めて少したってから)
//   ・ボーン付き (アニメーションする) モデルには効かない
//   ・実際の作り直しは SceneObjectManager (モデルのパスを "voxel:..." に置き換える) と Voxelizer
// ============================================================
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Model/Voxelizer.h"

namespace EGGEngine {

    class Voxelize : public Component {
    public:
        void Reflect(PropertyVisitor& v) override {
            v.Float("voxelSize", settings_.voxelSize, 0.005f);
            v.Float("threshold", settings_.threshold, 0.01f);
            v.Bool("fillSurface", settings_.fillSurface);
            v.Bool("dotLighting", settings_.dotLighting);
            if (v.ShowsUI()) {
                v.Label("voxelSize : ドット 1 個の大きさ (モデルの中の長さ。小さいほど細かい)");
                v.Label("threshold : ドットをどれだけ埋めていたら出すか (0〜1)");
                v.Label("fillSurface : 面が通っているドットも出す (板・閉じていないモデル用)");
                v.Label("dotLighting : ライト・影もドットのマスごとに当てる (オブジェクトの拡大 1・回転なし・位置がドットの倍数のとき、マスがドットとそろう)");
            }
        }

        // 保存されている値から設定を読む (SceneObjectManager が、コンポーネントを作らずに読む)
        static Voxelizer::Settings Read(const nlohmann::json& params) {
            Voxelizer::Settings s;
            s.voxelSize = params.value("voxelSize", s.voxelSize);
            s.threshold = params.value("threshold", s.threshold);
            s.fillSurface = params.value("fillSurface", s.fillSurface);
            s.dotLighting = params.value("dotLighting", s.dotLighting);
            return s;
        }

    private:
        Voxelizer::Settings settings_;
    };

} // namespace EGGEngine
