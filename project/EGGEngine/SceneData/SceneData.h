#pragma once
// ============================================================
// SceneData : シーンの配置情報(純粋なデータ)。Release でも使う。
//   エディタはこれを書き換え、SceneObjectManager がこれを見て実体を同期する。
// ============================================================
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/Math/Quaternion/Quaternion.h"

namespace EGGEngine {

    struct ColliderData {
        std::string type = "AABB";              // "AABB" | "Sphere" | "Capsule" | "Cylinder"
        Vector3 center{ 0.0f, 0.0f, 0.0f };     // オブジェクトのローカル座標
        Vector3 size{ 1.0f, 1.0f, 1.0f };       // AABB: 全幅
        bool isTrigger = false;                 // true: 押し出さず、重なったときにイベントだけ出す
        float radius = 0.5f;                    // Sphere / Capsule / Cylinder
        float height = 2.0f;                    // Capsule: 両端の半球を含めた全長 (Unity の CapsuleCollider と同じ) / Cylinder: 高さ
        // Cylinder : 縦向き (ワールドの Y 軸) の円柱。円形の床・台・柱に使う。
        //            オブジェクトの回転は無視し、位置と拡大率 (X/Z の大きい方 → 半径、Y → 高さ) だけを使う
        int direction = 1;                      // Capsule: 長い向き 0 = X, 1 = Y, 2 = Z
    };

    // コンポーネント1つ分のデータ。params は Reflect で公開された値(JSON)
    struct ComponentData {
        std::string type;                                        // "PlayerController"
        nlohmann::json params = nlohmann::json::object();
    };

    // Scene-wide directional lighting used by SceneObjectManager for all placed models.
    struct SceneLightingData {
        // 平行光源 (太陽の光) を使うか。false にすると平行光源の光が消え、ポイントライト・スポットライトだけで照らす
        //   (minBrightness は環境光として残るので、真っ暗にしたいときは minBrightness も 0 にする)
        bool enabled = true;
        Vector3 direction{ 0.0f, -1.0f, 0.0f };
        Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
        float intensity = 1.0f;
        int mode = 1; // 0: Lambert, 1: Half-Lambert, 2: unlit
        // 世界の最低輝度 (0 〜 1)。光が全く当たらない面でも、元の色のこの割合までは明るさを残す
        float minBrightness = 0.0f;
        // 鏡面反射 (ハイライト)。0: なし, 1: フォン (Phong), 2: ブリン・フォン (Blinn-Phong)
        int specularMode = 0;
        // 標準の光沢度 (大きいほど小さく鋭いハイライト)。マテリアルで光沢度を決めていないモデルはこれを使う
        float shininess = 32.0f;
        // ---- ボクセル (シーン全体) : 全部のモデルを立方体のドットにして、ライト・影もドットのマスごとにする ----
        //   (Voxelize コンポーネントの付いた物はそちらの設定。ボーン付き・UI の中の物は形はそのまま (ライトだけドットになる))
        bool voxelEnabled = false;
        float voxelSize = 0.25f;                // ドットの大きさ (ワールドの長さ)
        float voxelThreshold = 0.4f;
        bool voxelLighting = true;              // ライト・影もドットのマスごとに当てる
    };

    // 環境 (IBL)・背景・画作り。PBR マテリアル (Material コンポーネント) を付けた物の見た目に使う。
    //   Material の無い物は、今まで通り SceneLightingData だけで照らす (ここの設定の影響を受けない)
    struct SceneEnvironmentData {
        // ---- 環境 (環境光と映り込みの元になる、周りの景色) ----
        std::string source = "Procedural";      // "Procedural" : 空の色から作る / "HDRI" : パノラマ画像 (hdri) から作る
        std::string hdri;                       // 正距円筒図法 (横 2 : 縦 1) のパノラマ。.hdr (推奨) / .dds / .png / .jpg
        // 手続き生成の空の色 (sRGB。エディタの色そのまま)
        Vector4 skyZenith{ 0.36f, 0.50f, 0.72f, 1.0f };     // 真上
        Vector4 skyHorizon{ 0.78f, 0.80f, 0.84f, 1.0f };    // 地平線
        Vector4 ground{ 0.38f, 0.36f, 0.34f, 1.0f };        // 地面
        bool sunInSky = true;                   // 平行光源の向きに太陽を描く (金属に太陽が映る)
        float sunSize = 1.5f;                   // 太陽の見かけの半径 (度)
        float sunIntensity = 20.0f;             // 太陽の円盤の明るさ (平行光源の強さが掛かる)
        float diffuseIntensity = 1.0f;          // 環境光の強さ
        float specularIntensity = 1.0f;         // 映り込みの強さ
        float rotation = 0.0f;                  // 環境の Y 軸まわりの回転 (度)
        // ---- 背景 ----
        std::string background = "Color";       // "Color" : 今まで通り (画面のクリア色) / "Skybox" : 環境をそのまま背景に描く
        float skyboxIntensity = 1.0f;
        float skyboxBlur = 0.0f;                // 0 = くっきり、1 = 一番ぼかす
        // ---- 画作り (PBR の物とスカイボックスに掛かる) ----
        float exposure = 0.0f;                  // 露出 (EV)。+1 で 2 倍の明るさ
        std::string tonemap = "None";           // "None" / "ACES" / "Neutral" / "Reinhard"
    };

    // ポストプロセス (HDR の描画先 + ブルーム + 色の調整)。シーンに置いた 3D の物 (SceneObjectManager が描く物) に掛かる。
    //   有効にすると 3D の物を明るさの幅の広い (HDR) 画像に描き、光をにじませてから、露出・トーンマップ・色の調整をして画面に出す。
    //   露出とトーンマップは environment の exposure / tonemap を使う (有効なときは PBR 以外の物にも掛かる)
    //   UI・パーティクル・半透明の物は今まで通り (HDR の後に描く)
    struct ScenePostProcessData {
        bool enabled = false;                   // 今までのシーンの見た目を変えないよう、初めはオフ
        // ---- ブルーム (明るい所の光のにじみ) ----
        bool bloom = true;
        float bloomIntensity = 0.5f;            // にじみの強さ
        float bloomThreshold = 1.0f;            // この明るさより上がにじむ (1 = 真っ白より明るい所だけ)
        float bloomSoftKnee = 0.5f;             // しきい値の前後をなめらかにする幅 (0〜1)
        float bloomScatter = 0.7f;              // にじみの広がり (0〜1。大きいほど遠くまで)
        Vector4 bloomTint{ 1.0f, 1.0f, 1.0f, 1.0f };
        // ---- 色の調整 (カラーグレーディング) ----
        float temperature = 0.0f;               // 色温度 (-1 = 青っぽく / +1 = 黄色っぽく)
        float tint = 0.0f;                      // 色かぶり (-1 = 緑 / +1 = マゼンタ)
        float contrast = 0.0f;                  // コントラスト (-1〜1)
        float saturation = 0.0f;                // 彩度 (-1 = 白黒〜1)
        Vector4 colorFilter{ 1.0f, 1.0f, 1.0f, 1.0f };   // 全体に掛ける色 (sRGB)
        Vector3 lift{ 0.0f, 0.0f, 0.0f };       // 暗い所の色 (足す。-0.2〜0.2 くらい)
        Vector3 gamma{ 1.0f, 1.0f, 1.0f };      // 中間の明るさ (1 = そのまま)
        Vector3 gain{ 1.0f, 1.0f, 1.0f };       // 明るい所の色 (掛ける)
        // ---- 仕上げ ----
        float vignetteIntensity = 0.0f;         // 画面の四隅を暗くする強さ
        float vignetteSmoothness = 0.5f;        // 暗くなり方のなめらかさ
        float grain = 0.0f;                     // フィルムの粒子
    };

    // 平行光源の影 (シャドウマップ)。カメラの前の distance までの範囲に影を出す
    struct SceneShadowData {
        bool enabled = false;                   // 今までのシーンの見た目を変えないよう、初めはオフ
        int resolution = 2048;                  // シャドウマップの 1 辺 (1024 / 2048 / 4096)。大きいほど影がくっきり
        float distance = 30.0f;                 // カメラからどこまで影を出すか (広いほど 1 ピクセルが大きく、ぼやける)
        float strength = 1.0f;                  // 影の濃さ (0 = 影なし、1 = 光が全く届かない)
        float softness = 1.5f;                  // 影のふちのぼかし (シャドウマップのピクセル数)
        float depthBias = 0.0015f;              // 自分の面に影が出る (縞模様) のを防ぐずらし。大きすぎると影が物から離れる
        float normalBias = 1.5f;                // 面の向きへのずらし (シャドウマップのピクセル数)
        bool directional = true;                // 平行光源の影 (enabled がマスター。ポイント / スポットの影はライトごとの shadows)
        // ---- ポイントライト・スポットライトの影 (ライトの shadows をオンにした物だけ。それぞれ最大 4 つ) ----
        int spotResolution = 1024;              // スポットライトのシャドウマップ (512 / 1024 / 2048)
        int pointResolution = 512;              // ポイントライトのキューブの 1 面 (256 / 512 / 1024)。6 面描くので重い
        float localDepthBias = 0.0005f;         // 奥行きのずらし (ポイント・スポット共通)
        float localNormalBias = 1.5f;           // 面の向きへのずらし (シャドウマップのピクセル数)
    };

    struct SceneObjectData {
        uint32_t id = 0;
        std::string name = "Object";
        std::string modelPath;                  // "resources/models/tree/tree.obj"
        Vector3 translate{ 0.0f, 0.0f, 0.0f };
        // 回転はクォータニオン (rotation) が本体。オイラー角 (度) は GetEulerDegrees / SetEulerDegrees で読み書きする。
        //   eulerHint : Inspector に出すオイラー角 (度)。最後に角度で決めた値を覚えておき、rotation と同じ回転を表している間はそれを出す
        //   (オイラー角は同じ向きでも何通りもある (0° と 360° など) ので、入れた数字が勝手に変わらないように)
        Quaternion rotation = Quaternion::IdentityQuaternion();
        Vector3 eulerHint{ 0.0f, 0.0f, 0.0f };
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
        std::vector<ColliderData> colliders;
        std::vector<ComponentData> components;
        std::string tag;                        // "Player" など。トリガーの反応相手の判定に使う
        bool active = true;                     // false: 非表示・コンポーネント停止・トリガー判定なし
        bool castShadows = true;                // 影を落とす (シーンの影が有効なとき)
        bool receiveShadows = true;             // 影を受ける
        uint32_t parentId = 0;                  // 0 = 親なし。親がいる場合 translate/rotation/scale は親からの相対(ローカル)

        // オイラー角 (度。X → Y → Z の順に回す) で読む / 決める
        Vector3 GetEulerDegrees() const {
            if (Quaternion::SameRotation(Quaternion::MakeFromEulerDegrees(eulerHint), rotation)) return eulerHint;
            return Quaternion::ToEulerDegrees(rotation);
        }
        void SetEulerDegrees(const Vector3& degrees) {
            eulerHint = degrees;
            rotation = Quaternion::MakeFromEulerDegrees(degrees);
        }
        // クォータニオンで決める。表示用の角度は、前の角度になるべく近い表し方にする (179° → -179° のように跳ばない)
        void SetRotation(const Quaternion& q) {
            rotation = Quaternion::Normalize(q);
            const Vector3 previous = eulerHint;
            auto nearest = [&previous](Vector3 e) {
                auto wrap = [](float v, float reference) {
                    while (v - reference > 180.0f) v -= 360.0f;
                    while (v - reference < -180.0f) v += 360.0f;
                    return v;
                };
                return Vector3{ wrap(e.x, previous.x), wrap(e.y, previous.y), wrap(e.z, previous.z) };
            };
            const Vector3 a = nearest(Quaternion::ToEulerDegrees(rotation));
            // 同じ回転のもう 1 つの表し方 (x + 180, 180 - y, z + 180) も比べて、前の角度に近い方
            const Vector3 b = nearest(Vector3{ a.x + 180.0f, 180.0f - a.y, a.z + 180.0f });
            auto distance = [&previous](const Vector3& e) {
                return std::fabs(e.x - previous.x) + std::fabs(e.y - previous.y) + std::fabs(e.z - previous.z);
            };
            eulerHint = distance(b) < distance(a) ? b : a;
        }

        // 関節 (Joint コンポーネント) の今の姿勢。保存はせず、毎フレーム書き直す計算結果
        //   (編集中は SceneObjectManager がコンポーネントの設定値から、Play 中は JointComponent が書き込む)
        struct JointState {
            bool active = false;
            Vector3 anchor{ 0.0f, 0.0f, 0.0f };     // 回転の中心 (モデルのローカル座標)
            Vector3 normal{ 0.0f, 1.0f, 0.0f };     // anchor での面の向き (モデルのローカル)
            bool surfaceAxes = false;               // true: 面の向きから作った軸で回す / false: 親の軸で回す
            Vector3 angle{ 0.0f, 0.0f, 0.0f };      // 回転 (ラジアン。X → Y → Z の順)
        };
        mutable JointState joint;
    };

    class SceneData {
    public:
        std::vector<SceneObjectData> objects;
        SceneLightingData lighting;
        SceneEnvironmentData environment;
        SceneShadowData shadows;
        ScenePostProcessData postProcess;
        bool dirty = false;                     // 未保存の変更あり

        // 名前はモデルのファイル名から付ける。同じ名前が既にあれば末尾に 001, 002 … が付く
        uint32_t Add(const std::string& modelPath, const Vector3& position) {
            return AddNamed(std::filesystem::path(modelPath).stem().string(), modelPath, position);
        }

        // 名前を指定して追加する(同じ名前が既にあれば末尾に 001, 002 … が付く)。modelPath は空でもよい
        uint32_t AddNamed(const std::string& name, const std::string& modelPath, const Vector3& position, uint32_t parentId = 0);

        // シーン内でまだ使われていない名前を返す。
        //   "Cube" が無ければ "Cube"。あれば "Cube001", "Cube002" … の空いている最初の番号。
        //   "Cube001" のように既に番号付きの名前を渡した場合は、番号を外した "Cube" から数え直す。
        std::string MakeUniqueName(const std::string& desired) const;

        // 同じ親を持つ兄弟の中で、順番を1つ前(direction < 0)/ 後ろ(direction > 0)へ動かす。
        // ヒエラルキーの並び順 = UI の重なり順(後ろにあるほど手前に描かれる)なので、その入れ替えに使う。
        // 端にいて動かせないときは false
        bool MoveAmongSiblings(uint32_t id, int direction);

        // 同じ親の兄弟の中で、一番後ろ (toLast = true。UI では最前面) / 一番前 (false。UI では最背面) へ動かす
        bool MoveToSiblingEdge(uint32_t id, bool toLast);

        // 自分と、親・その親… が全部有効なら true。
        // Play 中の描画・コンポーネント実行・当たり判定は、これが true のオブジェクトだけが対象
        // (親を無効にすれば、子もまとめて消える)
        bool IsActiveInHierarchy(const SceneObjectData& object) const;

        // 子孫も一緒に削除する(親だけ消えて子が宙に浮かないように)
        void Remove(uint32_t id);

        // id が ancestor の子孫(子・孫…)なら true。親子の循環を防ぐのに使う
        bool IsDescendant(uint32_t id, uint32_t ancestor) const;

        // 複製する(子・孫も一緒に)。複製の名前は、末尾に 001, 002 … を付けて重複を避ける
        uint32_t Duplicate(uint32_t id);

        // Play 中の生成用: オブジェクトと子孫を丸ごと複製する(親子関係は複製同士で張り直す)。
        // 戻り値は新しい id の一覧(先頭が複製のルート)。元が無ければ空。
        std::vector<uint32_t> CloneTree(uint32_t id);

        // id のオブジェクト (無ければ nullptr)。id → 添字の表で引くので、オブジェクトが多くても速い
        SceneObjectData* Find(uint32_t id);
        const SceneObjectData* Find(uint32_t id) const;

        // コピー・貼り付け用 : id のオブジェクトと子孫を、そのまま (id も元のまま) 取り出す。先頭が id の物
        std::vector<SceneObjectData> CopyTree(uint32_t id) const;
        // CopyTree で取り出した物を、新しい id で足す (位置・回転・コンポーネントは同じ)。
        //   先頭の物の親は parentId (このシーンに無ければ親なし)、名前は重ならないように 001, 002 … を付ける。
        //   戻り値は新しい id の一覧 (先頭が貼り付けた物のルート)
        std::vector<uint32_t> PasteTree(const std::vector<SceneObjectData>& tree, uint32_t parentId);

        // -------------------- JSON --------------------
        // 保存するときと同じ JSON (元に戻す / やり直すで、変わったかを比べるのにも使う)
        nlohmann::json ToJson() const;
        bool SaveToFile(const std::string& path);

        // ファイルが無い/壊れている場合は false(空シーンのまま)
        bool LoadFromFile(const std::string& path);

    private:
        static nlohmann::json V3(const Vector3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
        static nlohmann::json V4(const Vector4& v) { return nlohmann::json::array({ v.x, v.y, v.z, v.w }); }

        static Vector3 ReadV3(const nlohmann::json& j, const char* key, Vector3 def);

        static Vector4 ReadV4(const nlohmann::json& j, const char* key, Vector4 def);

        uint32_t nextId_ = 1;

        // ---- Find を速くする表 (id → objects の添字) ----
        //   objects は public で、どこからでも足す・消す・並べ替えるので、表は「当てにしない」使い方をする :
        //     表で引いた添字のオブジェクトの id が合っていればそれを返す (ほとんどがこれ。1 回で引ける)
        //     合わない・表に無いときだけ前から探し、見つかったら表を作り直す (表が古かった)
        //   → objects をどう書き換えても、結果は前から探すのと同じ。見つからない id だけは今まで通り全部見る
        static constexpr size_t kNotFound = static_cast<size_t>(-1);
        size_t FindIndex(uint32_t id) const;
        mutable std::unordered_map<uint32_t, uint32_t> findIndex_;
    };

} // namespace EGGEngine
