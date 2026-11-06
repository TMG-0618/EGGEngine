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
#include <cstdio>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"
#include "EGGEngine/Math/Vector/Vector4/Vector4.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/Input/Input.h"          // DIK_ 定数

namespace EGGEngine {

    // ---------------- キー名 ⇔ DIKコード ----------------
    struct KeyEntry { const char* name; uint8_t code; };

    inline const std::vector<KeyEntry>& KeyTable() {
#define EGG_KEY(k) { #k, DIK_##k }
        static const std::vector<KeyEntry> table = {
            { "None", 0 },   // 未設定
            EGG_KEY(A), EGG_KEY(B), EGG_KEY(C), EGG_KEY(D), EGG_KEY(E), EGG_KEY(F), EGG_KEY(G),
            EGG_KEY(H), EGG_KEY(I), EGG_KEY(J), EGG_KEY(K), EGG_KEY(L), EGG_KEY(M), EGG_KEY(N),
            EGG_KEY(O), EGG_KEY(P), EGG_KEY(Q), EGG_KEY(R), EGG_KEY(S), EGG_KEY(T), EGG_KEY(U),
            EGG_KEY(V), EGG_KEY(W), EGG_KEY(X), EGG_KEY(Y), EGG_KEY(Z),
            EGG_KEY(UP), EGG_KEY(DOWN), EGG_KEY(LEFT), EGG_KEY(RIGHT),
            EGG_KEY(SPACE), EGG_KEY(LSHIFT), EGG_KEY(RETURN),
            EGG_KEY(ESCAPE), EGG_KEY(TAB), EGG_KEY(BACK),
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
        // 文字列を選択肢から選ぶ(動作の対象、モードなど)。options は表示用の候補一覧
        virtual void Choice(const char* name, std::string& value, const std::vector<std::string>& options) = 0;
        // 構造を持つパラメータ(キーフレーム列など)を JSON のまま保持する。専用エディタで編集する想定
        // 自由入力の文字列(タグ名、イベント名など)
        virtual void String(const char* name, std::string& value) = 0;
        virtual void Int(const char* name, int& value) = 0;
        // シーン内の別オブジェクトへの参照(id。0 = 未指定)。Inspector ではオブジェクト名のコンボボックスになる
        virtual void ObjectRef(const char* name, uint32_t& objectId) = 0;
        virtual void Json(const char* name, nlohmann::json& value) = 0;
        // 色(RGBA 各 0〜1)。Inspector ではカラーピッカーになる
        virtual void Color(const char* name, Vector4& value) = 0;
        // 複数行になりうる文章(UI に表示する文字など)。保存は String と同じ。Inspector では複数行の入力欄になる
        virtual void Text(const char* name, std::string& value) { String(name, value); }
        // Inspector に説明やプレビューを表示する(データ保存には含めない)
        virtual void Label(const char* /*text*/) {}
        // Inspector に出している (保存・読み込みではない) とき true。使わない項目を隠すのに使う (隠しても値は残る)
        virtual bool ShowsUI() const { return false; }
        // resources 以下のファイルへのパス。extensions は ".png;.jpg" のように ; 区切り(小文字)。
        // 保存は String と同じ。Inspector では該当ファイルの一覧から選ぶ(Project ウィンドウからのドロップも可)
        virtual void Asset(const char* name, std::string& path, const char* /*extensions*/) { String(name, path); }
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
        void Choice(const char* n, std::string& v, const std::vector<std::string>&) override { json_[n] = v; }
        void String(const char* n, std::string& v) override { json_[n] = v; }
        void Int(const char* n, int& v) override { json_[n] = v; }
        void ObjectRef(const char* n, uint32_t& v) override { json_[n] = v; }
        void Json(const char* n, nlohmann::json& v) override { json_[n] = v; }
        void Color(const char* n, Vector4& v) override { json_[n] = nlohmann::json::array({ v.x, v.y, v.z, v.w }); }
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
        void Vec3(const char* n, Vector3& v, float) override;
        void Key(const char* n, uint8_t& k) override;

        void Choice(const char* n, std::string& v, const std::vector<std::string>&) override {
            if (json_.contains(n) && json_.at(n).is_string()) v = json_.at(n).get<std::string>();
        }

        void Int(const char* n, int& v) override {
            if (json_.contains(n) && json_.at(n).is_number()) v = json_.at(n).get<int>();
        }
        void ObjectRef(const char* n, uint32_t& v) override {
            if (json_.contains(n) && json_.at(n).is_number()) v = json_.at(n).get<uint32_t>();
        }
        void String(const char* n, std::string& v) override {
            if (json_.contains(n) && json_.at(n).is_string()) v = json_.at(n).get<std::string>();
        }
        void Json(const char* n, nlohmann::json& v) override {
            if (json_.contains(n)) v = json_.at(n);
        }
        void Color(const char* n, Vector4& v) override;

    private:
        const nlohmann::json& json_;
    };

#ifdef EGG_EDITOR
    // ---------------- Inspector 表示 ----------------
    class ImGuiPropertyVisitor : public PropertyVisitor {
    public:
        bool ShowsUI() const override { return true; }
        void Float(const char* n, float& v, float speed) override;
        void Bool(const char* n, bool& v) override;
        void Vec3(const char* n, Vector3& v, float speed) override;
        void Key(const char* n, uint8_t& k) override;
        void Choice(const char* n, std::string& v, const std::vector<std::string>& options) override;
        // scene   : ObjectRef の候補(シーン内のオブジェクト一覧)を出すために使う
        // selfId  : 編集中のコンポーネントの持ち主。自分自身は候補から外す
        explicit ImGuiPropertyVisitor(const SceneData* scene = nullptr, uint32_t selfId = 0)
            : scene_(scene), selfId_(selfId) {
        }

        void Int(const char* n, int& v) override;

        void ObjectRef(const char* n, uint32_t& id) override;

        void String(const char* n, std::string& v) override;
        void Json(const char*, nlohmann::json&) override;   // 専用ウィンドウ(Animation 等)で編集する

        void Color(const char* n, Vector4& v) override;

        void Text(const char* n, std::string& v) override;
        void Label(const char* text) override;

        // Project ウィンドウからドラッグするときの種類名(画像)
        static constexpr const char* kTexturePayload = "ASSET_TEXTURE";
        // Project ウィンドウからドラッグするときの種類名(画像・モデル以外のファイル。フォントなど)
        static constexpr const char* kAssetPayload = "ASSET_FILE";

        void Asset(const char* n, std::string& path, const char* extensions) override;

        // path の拡張子が、";" 区切りの extensions のどれかと一致するか(大文字小文字は区別しない)
        static bool MatchesExtension(const std::string& path, const char* extensions);

        bool Changed() const { return changed_; }

    private:
        // extensions ごとのファイル一覧(Inspector を描くたびに探し直さないよう覚えておく)
        static std::vector<std::string>& AssetList(const char* extensions);

        // resources 以下から、該当する拡張子のファイルを全部探す
        static std::vector<std::string> ScanAssets(const char* extensions);

        const SceneData* scene_ = nullptr;
        uint32_t selfId_ = 0;
        bool changed_ = false;
    };
#endif

} // namespace EGGEngine
