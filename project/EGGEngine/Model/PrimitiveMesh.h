#pragma once
// ============================================================
// PrimitiveMesh : プリミティブ (基本の形) を、設定 (半径・大きさ・分割数など) からプログラムで作る
//
//   シーンのオブジェクトの modelPath に「primitive:<形>?<設定>=<値>&...」と書くと、
//   SceneObjectManager がファイルの代わりにここで形を作って表示する (ファイルは要らない)。
//     例: primitive:Torus?radius=0.35&tube=0.15&segments=48&sides=24
//   Inspector では、この設定をスライダーで変えられる (変えると形を作り直す)。
//
//   形 : Plane / Circle / Ring / Sphere / Torus / Cylinder / Cone / Triangle / Box
//   座標 : Y が上。板状の Plane / Circle / Ring は XZ 平面 (上向き)、Triangle は XY 平面に立つ
// ============================================================
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {
namespace PrimitiveMesh {

    constexpr const char* kPathPrefix = "primitive:";
    constexpr const char* kTexturePath = "resources/primitives/white.png";

    // 設定 1 つ分
    struct ParamDef {
        enum class Kind { Float, Int, Bool };
        const char* key;            // modelPath に書く名前
        const char* label;          // Inspector に出す名前
        Kind kind;
        float defaultValue;
        float min, max;
        float speed;                // ドラッグで変わる速さ (Float のとき)
        const char* help;           // 説明 (マウスを乗せると出る)
    };

    // 形 1 つ分
    struct TypeDef {
        const char* type;           // "Torus" など (オブジェクトの名前にもなる)
        const char* label;          // 日本語の名前
        const char* description;
        std::vector<ParamDef> params;
    };

    const std::vector<TypeDef>& Types();
    const TypeDef* FindType(const std::string& type);

    // 形と設定の値
    struct Spec {
        std::string type;
        std::map<std::string, float> values;
        float Get(const char* key) const;
    };

    // modelPath がプリミティブか (primitive: で始まる)
    bool IsPrimitivePath(const std::string& path);
    // modelPath → Spec (書かれていない設定は初期値)。形が分からなければ false
    bool Parse(const std::string& path, Spec& out);
    // Spec → modelPath
    std::string ToPath(const Spec& spec);
    // 初期設定
    Spec MakeDefault(const std::string& type);
    // 範囲に収める (内側の半径 < 外側の半径 など)
    void Validate(Spec& spec);

    // 作った形 (右手系・Y が上・左回りが表。OBJ ファイルと同じ向き)。triangles は 3 つずつ
    struct RawMesh {
        std::vector<Vector3> positions;
        std::vector<Vector3> normals;
        std::vector<Vector2> texcoords;
        std::vector<uint32_t> triangles;
    };
    RawMesh BuildRaw(const Spec& spec);
    // エンジンのモデルデータ (OBJ を読んだときと同じく、X を反転・V を反転・頂点の順を逆にする)。白いテクスチャ
    ModelData BuildModelData(const Spec& spec);

} // namespace PrimitiveMesh
} // namespace EGGEngine
