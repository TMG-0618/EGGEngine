#pragma once
// ============================================================
// Fracture : モデルを平面で切り分けて、破片のモデルを作る (Fracture コンポーネント)
//
//   ・分割面 (Plane) は、オブジェクトのローカル座標の「通る点」と「向き (法線)」。面は無限に広い
//     面を 1 枚ずつ順に当てて、今ある破片をそれぞれ 2 つに切る (N 枚で最大 2^N 個)
//     面がかすりもしない破片は、そのまま (切らない)
//   ・cap = true なら、切り口に面を張ってふさぐ (中身の詰まった破片)。切り口の輪郭を耳切り法で三角形にする
//     切り口の色 capColor (a が 0 なら、元の面と同じ色)
//   ・破片の頂点は、破片の中心 (外枠の箱の真ん中) が 0 になるようにずらす (回転・飛ばすときの中心)
//     中心はオブジェクトのローカル座標 (Piece::center)。破片のオブジェクトは「元のワールド行列 × center」に置く
//   ・元のモデルの Root の行列 (glTF など) は、頂点に焼き込む (破片の Root は単位行列)
//
//   モデルのパス (SceneObjectManager が GetOrLoadModel で作る。作った破片はパスごとにまとめて覚えておく)
//     破片 1 つ     : "fracture:p<番号>;<cap>;<r>,<g>,<b>,<a>;<面>/<面>/...|<元のパス>"
//     プレビュー    : "fracture:v<広げる量>;..."  (エディタ用。全部の破片を中心から外へずらして 1 つのモデルに)
//     <面> = "px,py,pz,nx,ny,nz"
//
//   ※切り口の輪郭は「閉じた線」にまとめてから三角形にする。閉じていないモデル (板など) は、ふさげない所が出る
//   ※ボーン付きのモデルは切らない (呼ぶ側で除く)
// ============================================================
#include <string>
#include <vector>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {
namespace Fracture {

    struct Plane {
        Vector3 point{ 0.0f, 0.0f, 0.0f };      // 面が通る点 (オブジェクトのローカル座標)
        Vector3 normal{ 0.0f, 1.0f, 0.0f };     // 面の向き (長さ 1)
    };

    // 切り方の設定 (パスに入る物)
    struct Settings {
        std::vector<Plane> planes;
        bool cap = true;                        // 切り口をふさぐ
        Vector4 capColor{ 0.0f, 0.0f, 0.0f, 0.0f };   // 切り口の色 (a = 0 なら元の面と同じ色)
    };

    // 面の数の上限 (2^8 = 256 個まで)
    constexpr int kMaxPlanes = 8;

    // 元のモデル (呼ぶ側が Model から用意する)
    struct Source {
        const ModelData* data = nullptr;
        Matrix4x4 root = Matrix4x4::MakeIdentity();     // 描くときに掛ける Root の行列 (破片には焼き込む)
        // メッシュごとの見た目 (data->meshes と同じ数。モデル全体の色・テクスチャも入れておく)
        std::vector<MaterialData> materials;
    };

    struct Piece {
        ModelData data;                         // 頂点は center が 0 になるようにずらしてある
        Vector3 center{ 0.0f, 0.0f, 0.0f };     // オブジェクトのローカル座標での破片の中心
        Vector3 halfSize{ 0.0f, 0.0f, 0.0f };   // 破片の外枠の箱の半分の大きさ (ローカル)
        std::vector<int> meshSource;            // data.meshes がそれぞれ元のどのメッシュか (-1 = 切り口)
    };

    // ---- パス ----
    bool IsFracturePath(const std::string& path);
    std::string MakePiecePath(const std::string& innerPath, const Settings& settings, int piece);
    std::string MakePreviewPath(const std::string& innerPath, const Settings& settings, float spread);
    // piece >= 0 なら破片 1 つ。-1 ならプレビュー (spread)
    struct PathInfo {
        std::string inner;
        Settings settings;
        int piece = -1;
        float spread = 0.0f;
    };
    bool ParsePath(const std::string& path, PathInfo& out);
    // 同じ切り方 (元のパス + 設定) を表す名前 (破片をまとめて覚えておくのに使う)
    std::string PiecesKey(const std::string& path);

    // ---- 作る ----
    // key の破片が覚えてあればそれを、無ければ作って覚える (最近の 24 通りまで覚える)
    const std::vector<Piece>& GetPieces(const std::string& key, const Source& source, const Settings& settings);
    // 切る (覚えない)
    std::vector<Piece> Build(const Source& source, const Settings& settings);
    // プレビュー : 全部の破片を、元の位置から外へ spread (モデルの大きさに対する割合) だけずらして、1 つのモデルに
    ModelData BuildPreview(const std::vector<Piece>& pieces, float spread);
    // 覚えている破片を全部忘れる
    void ClearCache();

    // 面を自動で決める (面が 1 枚も無いとき用) : 中心付近を通る、ばらばらの向きの count 枚
    std::vector<Plane> RandomPlanes(int count, const Vector3& center, float jitter, unsigned int seed);

} // namespace Fracture
} // namespace EGGEngine
