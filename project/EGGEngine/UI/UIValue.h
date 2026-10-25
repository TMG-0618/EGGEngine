#pragma once
// ============================================================
// UIValue.h : UI の文字(UIText)に出す値を、コードから名前を付けて登録する
//
//   ■使い方(コード側)
//     値を持っているクラスに Data をメンバとして置くだけ(UIGauge::Data と同じ書き方)。
//
//       #include "EGGEngine/UI/UIValue.h"
//
//       class ResultScene {
//           int   score_ = 0;
//           std::string winner_ = "WIN";
//           EGGEngine::UIValue::Data scoreValue_ { "Score", score_ };                 // 変数 → いつも最新の値を読む
//           EGGEngine::UIValue::Data winnerValue_{ "Winner", winner_ };               // 文字列の変数もよい
//           EGGEngine::UIValue::Data limitValue_ { "Time Limit", 60.0f };             // 固定値
//           EGGEngine::UIValue::Data ratioValue_ { "Ratio %", [this] { return GetRatio() * 100.0f; } };  // 関数
//       };
//
//     ・渡せるもの : 数値 / bool / 文字列(std::string・const char*)の変数・値、それらを返す関数・ラムダ
//     ・変数を渡したときは、その変数を「参照」する(値が変わるたびに Set する必要はない)
//     ・Data が作られている間だけ有効。持ち主が消えると自動で登録も消える(コピー・ムーブはできない)
//     ・同じ名前が複数あるときは、後から作られた方を使う
//
//   ■使い方(エディタ側)
//     UIText の text に %d / %.1f / %s などを書くと、Inspector に「何の値を出すか」の欄が 1 つずつ増える。
//     そこで上の名前を選ぶ。UIGauge::Data で登録した名前も選べる。
//
//   ■書ける書式(printf と同じ)
//     %d %i %u %x %X : 整数(小数は四捨五入)      %f %e %g : 小数     %s : そのまま(文字列・数値)
//     %5d(幅 5) %05d(0 で埋める) %.1f(小数 1 桁) %+d(+ を付ける) %-6s(左寄せ) %%(% という文字)
// ============================================================
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "EGGEngine/UI/UIGauge.h"

namespace EGGEngine::UIValue {

    // 値(数値か文字列)
    struct Value {
        bool isText = false;
        double number = 0.0;
        std::string text;
    };

    class Data;

    namespace detail {
        inline std::vector<const Data*>& Entries() {
            static std::vector<const Data*> entries;
            return entries;
        }
        // これまでに一度でも登録された名前(エディタの選択肢用。持ち主が消えても残す)
        inline std::vector<std::string>& KnownNames() {
            static std::vector<std::string> names;
            return names;
        }
        template <class> inline constexpr bool kAlwaysFalse = false;

        template <class R>
        Value ToValue(R&& r) {
            using U = std::remove_cvref_t<R>;
            Value v;
            if constexpr (std::is_same_v<U, bool>) {
                v.number = r ? 1.0 : 0.0;
            } else if constexpr (std::is_arithmetic_v<U> || std::is_enum_v<U>) {
                v.number = static_cast<double>(r);
            } else if constexpr (std::is_convertible_v<R, std::string>) {
                v.isText = true;
                v.text = std::string(std::forward<R>(r));
            } else {
                static_assert(kAlwaysFalse<R>, "UIValue: 数値・bool・文字列のどれかを渡してください");
            }
            return v;
        }
    }

    class Data {
    public:
        template <class T>
        Data(std::string name, T&& value) : name_(std::move(name)), getter_(MakeGetter(std::forward<T>(value))) {
            detail::Entries().push_back(this);
            auto& names = detail::KnownNames();
            if (!name_.empty() && std::find(names.begin(), names.end(), name_) == names.end()) names.push_back(name_);
        }
        ~Data() {
            auto& entries = detail::Entries();
            entries.erase(std::remove(entries.begin(), entries.end(), this), entries.end());
        }
        Data(const Data&) = delete;
        Data& operator=(const Data&) = delete;
        Data(Data&&) = delete;
        Data& operator=(Data&&) = delete;

        const std::string& GetName() const { return name_; }
        Value GetValue() const { return getter_ ? getter_() : Value{}; }

    private:
        template <class T>
        static std::function<Value()> MakeGetter(T&& value) {
            using U = std::remove_cvref_t<T>;
            if constexpr (std::is_invocable_v<U&> && !std::is_convertible_v<const U&, std::string>) {
                // 関数・ラムダ: 毎回呼ぶ
                return [f = U(std::forward<T>(value))]() mutable { return detail::ToValue(f()); };
            } else if constexpr (std::is_array_v<std::remove_reference_t<T>>) {
                // 文字列リテラル: 固定の文字列
                const std::string constant(value);
                return [constant]() { Value v; v.isText = true; v.text = constant; return v; };
            } else if constexpr (std::is_pointer_v<U>) {
                // const char*: 渡されたときの文字列(固定)
                const std::string constant = value != nullptr ? std::string(value) : std::string();
                return [constant]() { Value v; v.isText = true; v.text = constant; return v; };
            } else if constexpr (std::is_lvalue_reference_v<T>) {
                // 変数: 場所を覚えて、毎回読む
                const U* pointer = &value;
                return [pointer]() { return detail::ToValue(*pointer); };
            } else {
                // 値そのもの: 固定値
                const Value constant = detail::ToValue(value);
                return [constant]() { return constant; };
            }
        }

        std::string name_;
        std::function<Value()> getter_;
    };

    // 名前で値を探す(後から作られたものを優先)。無ければ UIGauge::Data の名前も探す
    inline bool TryGet(const std::string& name, Value& out) {
        if (name.empty()) return false;
        const auto& entries = detail::Entries();
        for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
            if ((*it)->GetName() == name) {
                out = (*it)->GetValue();
                return true;
            }
        }
        float number = 0.0f;
        if (UIGauge::TryGetValue(UIGauge::Kind::Data, name, number)) {
            out = Value{};
            out.number = number;
            return true;
        }
        return false;
    }

    // エディタの選択肢(UIValue の名前 + UIGauge::Data の名前)
    inline std::vector<std::string> Names() {
        std::vector<std::string> names = detail::KnownNames();
        for (const auto& name : UIGauge::Names(UIGauge::Kind::Data)) {
            if (std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    // ============================================================
    // 書式(%d など)
    // ============================================================
    struct FormatSpec {
        size_t begin = 0;       // text の中の位置('%' の場所)
        size_t length = 0;      // '%' から変換文字までの長さ
        std::string spec;       // 例: "%.1f"
        char conversion = 0;    // 例: 'f'
    };

    // text の中の書式を前から順に探す(%% は書式ではない)。書式として読めない % はそのままの文字として扱う
    inline std::vector<FormatSpec> ParseFormat(const std::string& text) {
        std::vector<FormatSpec> specs;
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] != '%') continue;
            if (i + 1 < text.size() && text[i + 1] == '%') { ++i; continue; }
            size_t j = i + 1;
            while (j < text.size() && std::string("-+ 0#").find(text[j]) != std::string::npos) ++j;
            while (j < text.size() && text[j] >= '0' && text[j] <= '9') ++j;
            if (j < text.size() && text[j] == '.') {
                ++j;
                while (j < text.size() && text[j] >= '0' && text[j] <= '9') ++j;
            }
            if (j >= text.size() || std::string("diuxXfFeEgGs").find(text[j]) == std::string::npos) continue;
            if (j - i > 12) continue;     // 長すぎる幅などは書式にしない
            FormatSpec spec;
            spec.begin = i;
            spec.length = j - i + 1;
            spec.spec = text.substr(i, spec.length);
            spec.conversion = text[j];
            specs.push_back(spec);
            i = j;
        }
        return specs;
    }

    // 1 つの値を、書式に合わせて文字にする
    inline std::string FormatValue(const FormatSpec& spec, const Value& value) {
        char buffer[512];
        const std::string flags = spec.spec.substr(0, spec.spec.size() - 1);   // "%" + フラグ・幅・精度
        const char c = spec.conversion;
        auto asText = [&](const std::string& s) {
            // 精度(%.3s)と幅(%8s)はそのまま使う
            std::snprintf(buffer, sizeof(buffer), (flags + "s").c_str(), s.c_str());
            return std::string(buffer);
        };
        if (value.isText) {
            return asText(value.text);
        }
        if (c == 's') {
            // 数値を %s で: 整数ならそのまま、小数なら必要な桁だけ
            const double rounded = static_cast<double>(static_cast<long long>(value.number));
            if (rounded == value.number) std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(value.number));
            else std::snprintf(buffer, sizeof(buffer), "%g", value.number);
            return asText(buffer);
        }
        if (std::string("diuxX").find(c) != std::string::npos) {
            const double r = value.number < 0.0 ? value.number - 0.5 : value.number + 0.5;   // 四捨五入
            const long long n = static_cast<long long>(r);
            if (c == 'd' || c == 'i') std::snprintf(buffer, sizeof(buffer), (flags + "lld").c_str(), n);
            else std::snprintf(buffer, sizeof(buffer), (flags + "ll" + c).c_str(), static_cast<unsigned long long>(n));
            return buffer;
        }
        std::snprintf(buffer, sizeof(buffer), spec.spec.c_str(), value.number);
        return buffer;
    }

    // text の書式を、names[i] の値で置き換えた文字を作る。
    //   値が見つからない(名前が空 / 登録されていない)書式は、missing の文字になる(空なら書式のまま残す)
    //   %% は % になる(書式が 1 つも無い text はそのまま返す)
    inline std::string Format(const std::string& text, const std::vector<std::string>& names, const std::string& missing = "--") {
        const std::vector<FormatSpec> specs = ParseFormat(text);
        if (specs.empty()) return text;
        std::string out;
        size_t cursor = 0;
        auto appendLiteral = [&](size_t from, size_t to) {
            for (size_t k = from; k < to; ++k) {
                out += text[k];
                if (text[k] == '%' && k + 1 < to && text[k + 1] == '%') ++k;   // %% → %
            }
        };
        for (size_t i = 0; i < specs.size(); ++i) {
            appendLiteral(cursor, specs[i].begin);
            Value value;
            const std::string name = i < names.size() ? names[i] : std::string();
            if (TryGet(name, value)) out += FormatValue(specs[i], value);
            else out += missing.empty() ? specs[i].spec : missing;
            cursor = specs[i].begin + specs[i].length;
        }
        appendLiteral(cursor, text.size());
        return out;
    }

} // namespace EGGEngine::UIValue
