#pragma once
// ============================================================
// Voxelizer : モデルを、立方体 (ドット) の集まりに作り直す (Voxelize コンポーネント)
//
//   ・モデルの中を voxelSize の格子で切り分けて、1 つの格子の中をモデルがどれだけ埋めているか (割合) を調べる
//     (格子の中に samples × samples × samples 個の点を置き、モデルの中にある点の割合。X 方向の線と面の交わりで、面の向き (+1 / -1) を足した数が 0 でなければ中。
//      いくつもの閉じた形が重なっていても (腕が胴に刺さっているなど)、重なった所に穴が開かない)
//   ・割合が threshold 以上の格子を立方体にして、外から見える面だけを作る (隣が空いている面)
//   ・色は、その格子の近くの面の色 (テクスチャ × 色) の平均。色の一覧を小さな画像にして、Library/VoxelCache に書く
//   ・格子はモデル (オブジェクト) と一緒に動く・回る。ボーン付き (アニメーションする) モデルは作り直さない
//
//   モデルのパス : "voxel:<voxelSize>,<threshold>,<fillSurface>,<dotLighting>|<元のパス>"
//   (SceneObjectManager が、Voxelize コンポーネントのあるオブジェクトのモデルを、このパスに置き換える)
// ============================================================
#include <string>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {
namespace Voxelizer {

    struct Settings {
        float voxelSize = 0.1f;         // ドット 1 個の大きさ (モデルの中の長さ)
        float threshold = 0.4f;         // これ以上埋まっている格子だけを出す (0〜1)
        bool fillSurface = false;       // 面が通っている格子も出す (板・閉じていないモデル用)
        bool dotLighting = true;        // ライト・影もドットのマスごとに当てる (作ったモデルのマテリアルに voxelSize を入れる)
    };

    // 1 つの軸の、格子の数の上限 (大きすぎるとドットを大きくする)
    constexpr int kMaxCellsPerAxis = 128;

    bool IsVoxelPath(const std::string& path);
    std::string MakePath(const std::string& innerPath, const Settings& settings);
    bool ParsePath(const std::string& path, std::string& innerPath, Settings& settings);

    // 元のモデル
    struct Source {
        const ModelData* data = nullptr;
        Matrix4x4 root = Matrix4x4::MakeIdentity();     // 描くときに掛ける Root の行列 (作り直したモデルには焼き込む)
        Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };        // モデル全体の色 (プリミティブの色)
        Vector2 uvScale{ 1.0f, 1.0f };
        Vector2 uvOffset{ 0.0f, 0.0f };
    };

    // 作り直す。cacheKey は色の画像の名前に使う (元のパス + 設定 + テクスチャの更新時刻など)
    bool Build(const Source& source, const Settings& settings, const std::string& cacheKey, ModelData& out, std::string* error = nullptr);

} // namespace Voxelizer
} // namespace EGGEngine
