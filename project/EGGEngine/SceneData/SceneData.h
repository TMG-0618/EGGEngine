#pragma once
// ============================================================
// SceneData : シーンの配置情報(純粋なデータ)。Release でも使う。
//   エディタはこれを書き換え、SceneObjectManager がこれを見て実体を同期する。
// ============================================================
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"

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
    };

    struct SceneObjectData {
        uint32_t id = 0;
        std::string name = "Object";
        std::string modelPath;                  // "resources/models/tree/tree.obj"
        Vector3 translate{ 0.0f, 0.0f, 0.0f };
        Vector3 rotate{ 0.0f, 0.0f, 0.0f };     // 度(degrees)で保存
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
        std::vector<ColliderData> colliders;
        std::vector<ComponentData> components;
        std::string tag;                        // "Player" など。トリガーの反応相手の判定に使う
        bool active = true;                     // false: 非表示・コンポーネント停止・トリガー判定なし
        uint32_t parentId = 0;                  // 0 = 親なし。親がいる場合 translate/rotate/scale は親からの相対(ローカル)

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

        SceneObjectData* Find(uint32_t id);
        const SceneObjectData* Find(uint32_t id) const;

        // -------------------- JSON --------------------
        bool SaveToFile(const std::string& path);

        // ファイルが無い/壊れている場合は false(空シーンのまま)
        bool LoadFromFile(const std::string& path);

    private:
        static nlohmann::json V3(const Vector3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
        static nlohmann::json V4(const Vector4& v) { return nlohmann::json::array({ v.x, v.y, v.z, v.w }); }

        static Vector3 ReadV3(const nlohmann::json& j, const char* key, Vector3 def);

        static Vector4 ReadV4(const nlohmann::json& j, const char* key, Vector4 def);

        uint32_t nextId_ = 1;
    };

} // namespace EGGEngine
