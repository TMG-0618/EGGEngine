#pragma once
// ============================================================
// PropertyVisitor
//   コンポーネントは Reflect(PropertyVisitor&) で「自分のパラメータ一覧」を1回だけ書く。
//   その一覧を、渡される Visitor の種類によって
//     - JsonWriteVisitor : JSON へ書き出す (保存)
//     - JsonReadVisitor  : JSON から読み込む (ロード / Play 開始)
//     - ImGuiPropertyVisitor : Inspector に表示・編集する
//   と使い分ける。パラメータを足すときは Reflect に1行足すだけ。
// ============================================================
#include <cstdint>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Input/Input.h"          // DIK_ 定数
#ifdef _DEBUG
#include "externals/imgui/imgui.h"
#endif

namespace EGGEngine {

    // ---------------- キー名 ⇔ DIKコード ----------------
    struct KeyEntry { const char* name; uint8_t code; };

    inline const std::vector<KeyEntry>& KeyTable() {
#define EGG_KEY(k) { #k, DIK_##k }
        static const std::vector<KeyEntry> table = {
            EGG_KEY(A), EGG_KEY(B), EGG_KEY(C), EGG_KEY(D), EGG_KEY(E), EGG_KEY(F), EGG_KEY(G),
            EGG_KEY(H), EGG_KEY(I), EGG_KEY(J), EGG_KEY(K), EGG_KEY(L), EGG_KEY(M), EGG_KEY(N),
            EGG_KEY(O), EGG_KEY(P), EGG_KEY(Q), EGG_KEY(R), EGG_KEY(S), EGG_KEY(T), EGG_KEY(U),
            EGG_KEY(V), EGG_KEY(W), EGG_KEY(X), EGG_KEY(Y), EGG_KEY(Z),
            EGG_KEY(UP), EGG_KEY(DOWN), EGG_KEY(LEFT), EGG_KEY(RIGHT),
            EGG_KEY(SPACE), EGG_KEY(LSHIFT), EGG_KEY(RETURN),
        };
#undef EGG_KEY
        return table;
    }

    // ---------------- 基底 ----------------
    class PropertyVisitor {
    public:
        virtual ~PropertyVisitor() = default;
        virtual void Float(const char* name, float& value, float dragSpeed = 0.1f) = 0;
        virtual void Bool(const char* name, bool& value) = 0;
        virtual void Vec3(const char* name, Vector3& value, float dragSpeed = 0.1f) = 0;
        virtual void Key(const char* name, uint8_t& dikCode) = 0;
    };

    // ---------------- JSON へ書き出し ----------------
    class JsonWriteVisitor : public PropertyVisitor {
    public:
        void Float(const char* n, float& v, float) override { json_[n] = v; }
        void Bool(const char* n, bool& v) override { json_[n] = v; }
        void Vec3(const char* n, Vector3& v, float) override { json_[n] = nlohmann::json::array({ v.x, v.y, v.z }); }
        void Key(const char* n, uint8_t& k) override {
            for (const auto& e : KeyTable()) if (e.code == k) { json_[n] = e.name; return; }
        }
        const nlohmann::json& Result() const { return json_; }

    private:
        nlohmann::json json_ = nlohmann::json::object();
    };

    // ---------------- JSON から読み込み(無い項目はコード側の初期値のまま) ----------------
    class JsonReadVisitor : public PropertyVisitor {
    public:
        explicit JsonReadVisitor(const nlohmann::json& j) : json_(j) {}

        void Float(const char* n, float& v, float) override {
            if (json_.contains(n) && json_.at(n).is_number()) v = json_.at(n).get<float>();
        }
        void Bool(const char* n, bool& v) override {
            if (json_.contains(n) && json_.at(n).is_boolean()) v = json_.at(n).get<bool>();
        }
        void Vec3(const char* n, Vector3& v, float) override {
            if (json_.contains(n) && json_.at(n).is_array() && json_.at(n).size() == 3) {
                const auto& a = json_.at(n);
                v = Vector3{ a[0].get<float>(), a[1].get<float>(), a[2].get<float>() };
            }
        }
        void Key(const char* n, uint8_t& k) override {
            if (!json_.contains(n) || !json_.at(n).is_string()) return;
            const std::string s = json_.at(n).get<std::string>();
            for (const auto& e : KeyTable()) if (s == e.name) { k = e.code; return; }
        }

    private:
        const nlohmann::json& json_;
    };

#ifdef _DEBUG
    // ---------------- Inspector 表示 ----------------
    class ImGuiPropertyVisitor : public PropertyVisitor {
    public:
        void Float(const char* n, float& v, float speed) override { changed_ |= ImGui::DragFloat(n, &v, speed); }
        void Bool(const char* n, bool& v) override { changed_ |= ImGui::Checkbox(n, &v); }
        void Vec3(const char* n, Vector3& v, float speed) override { changed_ |= ImGui::DragFloat3(n, &v.x, speed); }
        void Key(const char* n, uint8_t& k) override {
            const char* current = "?";
            for (const auto& e : KeyTable()) if (e.code == k) current = e.name;
            if (ImGui::BeginCombo(n, current)) {
                for (const auto& e : KeyTable()) {
                    if (ImGui::Selectable(e.name, e.code == k)) { k = e.code; changed_ = true; }
                }
                ImGui::EndCombo();
            }
        }
        bool Changed() const { return changed_; }

    private:
        bool changed_ = false;
    };
#endif

} // namespace EGGEngine