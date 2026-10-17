#pragma once
// ============================================================
// UIGauge.h : ゲージ(UIGauge コンポーネント)に出す値を、コードから登録する
//
//   ■使い方(コード側)
//     ゲージに出したい値を持っているクラスに、Max(最大値)と Data(今の値)をメンバとして置くだけ。
//     名前を付けておくと、エディタの UIGauge の max / data の欄でその名前を選べるようになる。
//
//       #include "EGGEngine/UI/UIGauge.h"
//
//       class Player {
//           int   hp_    = 100;
//           int   hpMax_ = 100;
//           float stamina_ = 3.0f;
//
//           EGGEngine::UIGauge::Max  hpMaxGauge_{ "Player HP", hpMax_ };      // 変数を渡す → いつも最新の値を読む
//           EGGEngine::UIGauge::Data hpGauge_   { "Player HP", hp_ };
//           EGGEngine::UIGauge::Max  staminaMax_{ "Stamina", 3.0f };          // 数値を直接渡す → 固定の最大値
//           EGGEngine::UIGauge::Data staminaNow_{ "Stamina", stamina_ };
//           EGGEngine::UIGauge::Data chargeNow_ { "Charge", [this] { return GetChargeRate(); } };  // 関数(ラムダ)を渡す → 毎回呼んで値を作る
//       };
//
//     ・渡せるもの : 数値の変数(int / float / double / uint32_t など。float に変換できる型なら何でも)、
//                   数値そのもの(固定値)、数値を返す関数・ラムダ
//     ・変数を渡したときは、その変数を「参照」する。値が変わるたびに Set する必要はない
//     ・Max / Data が作られている間だけ有効。持ち主のオブジェクトが消えると自動で登録も消える
//     ・同じ名前が複数あるときは、後から作られた方を使う
//       (敵ごとの体力バーのように「同じ種類がたくさん」あるものには向かない。1つしかないもの用)
//     ・Max / Data はコピー・ムーブできない(変数の場所を覚えているため)。
//       これを持つクラスもコピーできなくなるので、new / unique_ptr などで持つこと
//
//   ■使い方(エディタ側)
//     UI の画像に UIGauge コンポーネントを付け、max と data で上の名前を選ぶ。
//     画像は「data / max」の割合だけ表示され、残りは切り取られる(減っていく向きも選べる)。
// ============================================================
#include <algorithm>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace EGGEngine::UIGauge {

    enum class Kind { Max, Data };

    class Source;

    namespace detail {
        struct Entry {
            Kind kind;
            const Source* source;
        };
        // 今ある Max / Data(作られた順)
        inline std::vector<Entry>& Entries() {
            static std::vector<Entry> entries;
            return entries;
        }
        // これまでに一度でも登録された名前(エディタの選択肢用。持ち主が消えても残す)
        inline std::vector<std::string>& KnownNames(Kind kind) {
            static std::vector<std::string> maxNames;
            static std::vector<std::string> dataNames;
            return kind == Kind::Max ? maxNames : dataNames;
        }
        template <class> inline constexpr bool kAlwaysFalse = false;
    }

    // Max / Data の共通部分
    class Source {
    public:
        Source(const Source&) = delete;
        Source& operator=(const Source&) = delete;
        Source(Source&&) = delete;
        Source& operator=(Source&&) = delete;

        ~Source() {
            auto& entries = detail::Entries();
            entries.erase(std::remove_if(entries.begin(), entries.end(),
                [this](const detail::Entry& e) { return e.source == this; }), entries.end());
        }

        const std::string& GetName() const { return name_; }
        Kind GetKind() const { return kind_; }
        float GetValue() const { return getter_ ? getter_() : 0.0f; }

    protected:
        template <class T>
        Source(Kind kind, std::string name, T&& value)
            : kind_(kind), name_(std::move(name)), getter_(MakeGetter(std::forward<T>(value))) {
            detail::Entries().push_back({ kind_, this });
            auto& names = detail::KnownNames(kind_);
            if (!name_.empty() && std::find(names.begin(), names.end(), name_) == names.end()) names.push_back(name_);
        }

    private:
        template <class T>
        static std::function<float()> MakeGetter(T&& value) {
            using U = std::remove_cvref_t<T>;
            if constexpr (std::is_invocable_v<U&>) {
                // 関数・ラムダ: 毎回呼ぶ
                return [f = U(std::forward<T>(value))]() mutable { return static_cast<float>(f()); };
            } else if constexpr (std::is_convertible_v<const U&, float>) {
                if constexpr (std::is_lvalue_reference_v<T>) {
                    // 変数: 場所を覚えて、毎回読む
                    const U* pointer = &value;
                    return [pointer]() { return static_cast<float>(*pointer); };
                } else {
                    // 数値そのもの: 固定値
                    const float constant = static_cast<float>(value);
                    return [constant]() { return constant; };
                }
            } else {
                static_assert(detail::kAlwaysFalse<T>, "UIGauge: 数値の変数・数値・数値を返す関数のどれかを渡してください");
            }
        }

        Kind kind_;
        std::string name_;
        std::function<float()> getter_;
    };

    // ゲージの最大値
    class Max final : public Source {
    public:
        template <class T>
        Max(std::string name, T&& value) : Source(Kind::Max, std::move(name), std::forward<T>(value)) {}
    };

    // ゲージの今の値
    class Data final : public Source {
    public:
        template <class T>
        Data(std::string name, T&& value) : Source(Kind::Data, std::move(name), std::forward<T>(value)) {}
    };

    // 名前で値を探す(後から作られたものを優先)。見つからなければ false
    inline bool TryGetValue(Kind kind, const std::string& name, float& out) {
        if (name.empty()) return false;
        const auto& entries = detail::Entries();
        for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
            if (it->kind == kind && it->source->GetName() == name) {
                out = it->source->GetValue();
                return true;
            }
        }
        return false;
    }

    // エディタの選択肢(これまでに登録された名前)
    inline std::vector<std::string> Names(Kind kind) {
        std::vector<std::string> names = detail::KnownNames(kind);
        std::sort(names.begin(), names.end());
        return names;
    }

} // namespace EGGEngine::UIGauge
