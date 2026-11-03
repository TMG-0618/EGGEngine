#include "EGGEngine/AI/BehaviorTreeValue.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace EGGEngine::AI {

    namespace {
        float Length(const BTVec& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

        // 文字列を数として読む (読めなければ false)
        bool ParseNumber(const std::string& s, float& out) {
            if (s.empty()) return false;
            char* end = nullptr;
            const float v = std::strtof(s.c_str(), &end);
            if (!end || end == s.c_str()) return false;
            while (*end == ' ' || *end == '\t') ++end;
            if (*end != '\0') return false;
            out = v;
            return true;
        }

        std::string Format(float v) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
            return buf;
        }
    } // namespace

    float BTValue::AsNumber() const {
        switch (kind) {
        case Kind::Number: return number;
        case Kind::Bool:   return boolean ? 1.0f : 0.0f;
        case Kind::Vector: return Length(vector);
        case Kind::String: { float v = 0.0f; return ParseNumber(text, v) ? v : 0.0f; }
        default: return 0.0f;
        }
    }

    bool BTValue::AsBool() const {
        switch (kind) {
        case Kind::Number: return number != 0.0f;
        case Kind::Bool:   return boolean;
        case Kind::Vector: return vector.x != 0.0f || vector.y != 0.0f || vector.z != 0.0f;
        case Kind::String: return !text.empty() && text != "false" && text != "False" && text != "0";
        case Kind::Object: return object != 0;
        default: return false;
        }
    }

    BTVec BTValue::AsVector() const {
        if (kind == Kind::Vector) return vector;
        const float n = AsNumber();
        return BTVec{ n, n, n };
    }

    std::string BTValue::ToString() const {
        switch (kind) {
        case Kind::Number: return Format(number);
        case Kind::Bool:   return boolean ? "true" : "false";
        case Kind::Vector: return "(" + Format(vector.x) + ", " + Format(vector.y) + ", " + Format(vector.z) + ")";
        case Kind::String: return text;
        case Kind::Object: return object ? "#" + std::to_string(object) : std::string("(none)");
        default: return "";
        }
    }

    const char* BTValue::KindName(Kind k) {
        switch (k) {
        case Kind::None:   return "None";
        case Kind::Number: return "Number";
        case Kind::Bool:   return "Bool";
        case Kind::Vector: return "Vector";
        case Kind::String: return "String";
        case Kind::Object: return "Object";
        }
        return "None";
    }

    bool BTValue::KindFromName(const std::string& s, Kind& out) {
        static const Kind all[] = { Kind::None, Kind::Number, Kind::Bool, Kind::Vector, Kind::String, Kind::Object };
        for (Kind k : all) if (s == KindName(k)) { out = k; return true; }
        return false;
    }

    nlohmann::json BTValue::ToJson() const {
        nlohmann::json j;
        j["kind"] = KindName(kind);
        switch (kind) {
        case Kind::Number: j["value"] = number; break;
        case Kind::Bool:   j["value"] = boolean; break;
        case Kind::Vector: j["value"] = nlohmann::json::array({ vector.x, vector.y, vector.z }); break;
        case Kind::String: j["value"] = text; break;
        case Kind::Object: j["value"] = object; break;
        default: break;
        }
        return j;
    }

    BTValue BTValue::FromJson(const nlohmann::json& j) {
        BTValue v;
        if (!j.is_object()) return v;
        if (!KindFromName(j.value("kind", std::string()), v.kind)) return BTValue();
        if (!j.contains("value")) return v;
        const auto& x = j["value"];
        switch (v.kind) {
        case Kind::Number: if (x.is_number()) v.number = x.get<float>(); break;
        case Kind::Bool:   if (x.is_boolean()) v.boolean = x.get<bool>(); break;
        case Kind::Vector:
            if (x.is_array() && x.size() >= 3 && x[0].is_number() && x[1].is_number() && x[2].is_number()) {
                v.vector = BTVec{ x[0].get<float>(), x[1].get<float>(), x[2].get<float>() };
            }
            break;
        case Kind::String: if (x.is_string()) v.text = x.get<std::string>(); break;
        case Kind::Object: if (x.is_number_unsigned() || x.is_number_integer()) v.object = x.get<uint32_t>(); break;
        default: break;
        }
        return v;
    }

    BTValue BTValue::Parse(const std::string& s) {
        float n = 0.0f;
        if (ParseNumber(s, n)) return Number(n);
        if (s == "true" || s == "True") return Bool(true);
        if (s == "false" || s == "False") return Bool(false);
        return String(s);
    }

    bool operator==(const BTValue& a, const BTValue& b) {
        using K = BTValue::Kind;
        if (a.kind == K::None || b.kind == K::None) return a.kind == b.kind;
        if (a.kind == K::Object || b.kind == K::Object) {
            return a.kind == b.kind && a.object == b.object;
        }
        if (a.kind == K::String && b.kind == K::String) return a.text == b.text;
        if (a.kind == K::String || b.kind == K::String) {
            // 文字列と数 : 文字列が数として読めれば数で比べる。読めなければ表示の文字列で比べる
            const BTValue& s = a.kind == K::String ? a : b;
            const BTValue& o = a.kind == K::String ? b : a;
            float n = 0.0f;
            if (o.kind != K::Vector && ParseNumber(s.text, n)) return n == o.AsNumber();
            if (o.kind == K::Bool) return s.AsBool() == o.boolean;
            return s.text == o.ToString();
        }
        if (a.kind == K::Vector || b.kind == K::Vector) {
            const BTVec x = a.AsVector(), y = b.AsVector();
            return x.x == y.x && x.y == y.y && x.z == y.z;
        }
        return a.AsNumber() == b.AsNumber();
    }

} // namespace EGGEngine::AI
