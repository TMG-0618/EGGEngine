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
//        エフェクト用 : Tube (ふた無しの筒。上下の半径・扇形にできる) / Cross (十字に組んだ板) /
//                       Crescent (三日月の帯。両端が細い弧。ひっかき・斬撃の跡)
//        Circle / Ring / Sphere / Torus / Tube は arc (度) で一部だけ (扇形・半球など) にできる
//   座標 : Y が上。板状の Plane / Circle / Ring は XZ 平面 (上向き)、Triangle は XY 平面に立つ
//
//   マテリアル (どの形にも付けられる。初期値のままなら modelPath には書かない)
//     tex   : テクスチャ (空 = 白)。形の UV に合わせて貼られる (UV の並びは Primitives ウィンドウ / Inspector で見られる)
//     blend : Opaque (不透明) / Alpha (半透明。透過画像の奥が見える) / Add (加算。光るエフェクト) / Multiply / Screen / Subtract
//     lit   : ライトの影響を受けるか (エフェクトはオフが多い)
//     color : 色 (テクスチャに掛ける。a で全体の透明度)
//     uv    : UV のくり返し (U, V) とずらし (U, V)
// ============================================================
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "EGGEngine/Core/MyEngineTypes.h"

namespace EGGEngine {
namespace PrimitiveMesh {

    constexpr const char* kPathPrefix = "primitive:";
    constexpr const char* kTexturePath = "EngineResources/Primitives/white.png";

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

    // 色の重ね方 (Model::BlendMode に対応)
    const std::vector<std::string>& BlendNames();

    // 見た目の設定
    struct MaterialSpec {
        std::string texture;                        // 空 = 白
        std::string blend = "Opaque";               // BlendNames() のどれか
        bool lighting = true;
        float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        float uvScale[2] = { 1.0f, 1.0f };
        float uvOffset[2] = { 0.0f, 0.0f };
        bool IsTransparent() const { return blend != "Opaque"; }
    };

    // 形と設定の値
    struct Spec {
        std::string type;
        std::map<std::string, float> values;
        MaterialSpec material;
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
        size_t frontTriangleCount = 0;      // 表の三角形の数 (両面のとき、後ろに裏向きの三角形が続く)。UV の表示に使う
    };
    RawMesh BuildRaw(const Spec& spec);
    // エンジンのモデルデータ (OBJ を読んだときと同じく、X を反転・V を反転・頂点の順を逆にする)。白いテクスチャ
    ModelData BuildModelData(const Spec& spec);

} // namespace PrimitiveMesh
} // namespace EGGEngine
