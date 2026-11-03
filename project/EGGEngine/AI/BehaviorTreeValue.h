#pragma once
// ============================================================
// BehaviorTreeValue : ビヘイビアツリーの「値」(値ノードが計算して、ツリーのノードへ流す物)
//   Release でも使う。ゲーム世界には依存しない (世界から読むところは World インターフェース越し)
//
//   BTValue : 何でも入る値。数 / 真偽 / ベクトル / 文字列 / オブジェクト
//     型が違っても、使う側が必要な形に変える (数 → 真偽は 0 以外が true、ベクトル → 数は長さ、など)
//
//   World : ゲームの世界から値を読み書きする窓口 (BehaviorTreeAgent が作る。エディタの Dry Run では無し)
//     オブジェクトの「コンポーネント名 + 値の名前」で、C++ のコンポーネントの値も AngelScript の変数も読める。
//     コンポーネント名 "Transform" は、位置・向き・拡大率など (kTransformFields)
// ============================================================
#include <cstdint>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>

namespace EGGEngine::AI {

    struct BTVec {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };

    struct BTValue {
        enum class Kind { None, Number, Bool, Vector, String, Object };

        Kind kind = Kind::None;
        float number = 0.0f;
        bool boolean = false;
        BTVec vector;
        std::string text;
        uint32_t object = 0;        // オブジェクトの id (0 = 無し)

        static BTValue Number(float v) { BTValue r; r.kind = Kind::Number; r.number = v; return r; }
        static BTValue Bool(bool v) { BTValue r; r.kind = Kind::Bool; r.boolean = v; return r; }
        static BTValue Vector(const BTVec& v) { BTValue r; r.kind = Kind::Vector; r.vector = v; return r; }
        static BTValue Vector(float x, float y, float z) { return Vector(BTVec{ x, y, z }); }
        static BTValue String(const std::string& v) { BTValue r; r.kind = Kind::String; r.text = v; return r; }
        static BTValue Object(uint32_t id) { BTValue r; r.kind = Kind::Object; r.object = id; return r; }

        bool IsNone() const { return kind == Kind::None; }

        // 型を変えて読む
        float AsNumber() const;         // 真偽 → 0 / 1、ベクトル → 長さ、文字列 → 数として読めればその数、オブジェクト → 0
        bool AsBool() const;            // 数 → 0 以外、文字列 → 空でも "false" "0" でもない、ベクトル → 0 でない、オブジェクト → 有る
        BTVec AsVector() const;         // 数 → (n, n, n)
        std::string ToString() const;   // 表示用 (Action の引数にも使う)

        nlohmann::json ToJson() const;
        static BTValue FromJson(const nlohmann::json& j);
        // 入力欄の文字列から作る : 数として読めれば数、"true" / "false" なら真偽、それ以外は文字列
        static BTValue Parse(const std::string& s);

        static const char* KindName(Kind k);
        static bool KindFromName(const std::string& s, Kind& out);
    };

    bool operator==(const BTValue& a, const BTValue& b);
    inline bool operator!=(const BTValue& a, const BTValue& b) { return !(a == b); }

    // ============================================================
    // World : ゲームの世界 (ビヘイビアツリーを動かしているオブジェクトから見た世界)
    // ============================================================
    class World {
    public:
        virtual ~World() = default;
        // ツリーを動かしているオブジェクト
        virtual uint32_t Self() const = 0;
        // 見つからなければ 0
        virtual uint32_t FindByName(const std::string& name) = 0;
        virtual uint32_t FindByTag(const std::string& tag) = 0;
        virtual uint32_t FindChild(uint32_t parent, const std::string& name) = 0;
        virtual uint32_t Parent(uint32_t object) = 0;
        // object の component (index 番目、0 から) の field を読む / 書く。見つからなければ false
        virtual bool Read(uint32_t object, const std::string& component, int index, const std::string& field, BTValue& out) = 0;
        virtual bool Write(uint32_t object, const std::string& component, int index, const std::string& field, const BTValue& value) = 0;
    };

    // "Transform" で読める値
    struct TransformField { const char* name; const char* kind; const char* description; bool writable; };
    inline const std::vector<TransformField>& TransformFields() {
        static const std::vector<TransformField> fields = {
            { "position",      "Vector", "ワールド座標の位置", true },
            { "localPosition", "Vector", "親から見た位置", true },
            { "rotation",      "Vector", "回転 (度)", true },
            { "scale",         "Vector", "拡大率", true },
            { "forward",       "Vector", "前 (+Z) の向き", false },
            { "right",         "Vector", "右 (+X) の向き", false },
            { "up",            "Vector", "上 (+Y) の向き", false },
            { "active",        "Bool",   "表示されているか (親も含めて)", true },
            { "exists",        "Bool",   "オブジェクトがあるか (消えていないか)", false },
            { "name",          "String", "名前", false },
            { "tag",           "String", "タグ", true },
        };
        return fields;
    }
    constexpr const char* kTransformComponent = "Transform";

} // namespace EGGEngine::AI
