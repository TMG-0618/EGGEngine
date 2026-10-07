#pragma once
// ============================================================
// SceneData : シーンの配置情報(純粋なデータ)。Release でも使う。
//   エディタはこれを書き換え、SceneObjectManager がこれを見て実体を同期する。
// ============================================================
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Math/Vector/Vector3/Vector3.h"

namespace EGGEngine {

    struct ColliderData {
        std::string type = "AABB";              // "AABB" | "Sphere"
        Vector3 center{ 0.0f, 0.0f, 0.0f };     // オブジェクトのローカル座標
        Vector3 size{ 1.0f, 1.0f, 1.0f };       // AABB: 全幅
        bool isTrigger = false;                 // true: 押し出さず、重なったときにイベントだけ出す
        float radius = 0.5f;                    // Sphere
    };

    // コンポーネント1つ分のデータ。params は Reflect で公開された値(JSON)
    struct ComponentData {
        std::string type;                                        // "PlayerController"
        nlohmann::json params = nlohmann::json::object();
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
    };

    class SceneData {
    public:
        std::vector<SceneObjectData> objects;
        bool dirty = false;                     // 未保存の変更あり

        uint32_t Add(const std::string& modelPath, const Vector3& position) {
            SceneObjectData o;
            o.id = nextId_++;
            o.modelPath = modelPath;
            o.name = std::filesystem::path(modelPath).stem().string();
            o.translate = position;
            objects.push_back(std::move(o));
            dirty = true;
            return objects.back().id;
        }

        // 子孫も一緒に削除する(親だけ消えて子が宙に浮かないように)
        void Remove(uint32_t id) {
            std::vector<uint32_t> victims{ id };
            for (size_t i = 0; i < victims.size(); ++i) {
                for (const auto& o : objects) {
                    if (o.parentId == victims[i]) victims.push_back(o.id);
                }
            }
            objects.erase(std::remove_if(objects.begin(), objects.end(),
                [&victims](const SceneObjectData& o) {
                    return std::find(victims.begin(), victims.end(), o.id) != victims.end();
                }), objects.end());
            dirty = true;
        }

        // id が ancestor の子孫(子・孫…)なら true。親子の循環を防ぐのに使う
        bool IsDescendant(uint32_t id, uint32_t ancestor) const {
            for (int guard = 0; guard < 1024 && id != 0; ++guard) {
                const SceneObjectData* o = Find(id);
                if (!o) return false;
                id = o->parentId;
                if (id == ancestor) return true;
            }
            return false;
        }

        uint32_t Duplicate(uint32_t id) {
            const SceneObjectData* src = Find(id);
            if (!src) return 0;
            SceneObjectData copy = *src;        // push_back 前にコピー(参照無効化対策)
            copy.id = nextId_++;
            copy.name += "_copy";
            objects.push_back(std::move(copy));
            dirty = true;
            return objects.back().id;
        }

        SceneObjectData* Find(uint32_t id) {
            for (auto& o : objects) if (o.id == id) return &o;
            return nullptr;
        }
        const SceneObjectData* Find(uint32_t id) const {
            for (auto& o : objects) if (o.id == id) return &o;
            return nullptr;
        }

        // -------------------- JSON --------------------
        bool SaveToFile(const std::string& path) {
            using json = nlohmann::json;
            json root;
            root["version"] = 1;
            root["objects"] = json::array();
            for (const auto& o : objects) {
                json colliders = json::array();
                for (const auto& c : o.colliders) {
                    colliders.push_back({
                        { "type", c.type },
                        { "center", V3(c.center) },
                        { "size", V3(c.size) },
                        { "radius", c.radius },
                        { "isTrigger", c.isTrigger } });
                }
                // コンポーネントは "type" とパラメータを同じ階層に並べて保存(人が読みやすい形)
                json components = json::array();
                for (const auto& c : o.components) {
                    json cj = c.params;
                    cj["type"] = c.type;
                    components.push_back(std::move(cj));
                }
                root["objects"].push_back({
                    { "id", o.id },{ "name", o.name },{ "model", o.modelPath },
                    { "translate", V3(o.translate) },
                    { "rotate", V3(o.rotate) },
                    { "scale", V3(o.scale) },
                    { "colliders", colliders },
                    { "components", components },
                    { "parent", o.parentId },
                    { "tag", o.tag },
                    { "active", o.active } });
            }

            std::filesystem::path p(path);
            std::error_code ec;
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
            std::ofstream f(p);
            if (!f.is_open()) return false;
            f << root.dump(4);
            dirty = false;
            return true;
        }

        // ファイルが無い/壊れている場合は false(空シーンのまま)
        bool LoadFromFile(const std::string& path) {
            using json = nlohmann::json;
            objects.clear();
            nextId_ = 1;
            dirty = false;

            std::ifstream f(path);
            if (!f.is_open()) return false;
            json root = json::parse(f, nullptr, /*exceptions*/ false);
            if (root.is_discarded() || !root.contains("objects")) return false;

            for (const auto& j : root["objects"]) {
                SceneObjectData o;
                o.id = j.value("id", nextId_);
                o.name = j.value("name", std::string("Object"));
                o.modelPath = j.value("model", std::string());
                o.translate = ReadV3(j, "translate", { 0.0f, 0.0f, 0.0f });
                o.rotate = ReadV3(j, "rotate", { 0.0f, 0.0f, 0.0f });
                o.scale = ReadV3(j, "scale", { 1.0f, 1.0f, 1.0f });
                o.parentId = j.value("parent", 0u);
                o.tag = j.value("tag", std::string());
                o.active = j.value("active", true);
                if (j.contains("colliders")) {
                    for (const auto& cj : j["colliders"]) {
                        ColliderData c;
                        c.type = cj.value("type", std::string("AABB"));
                        c.center = ReadV3(cj, "center", { 0.0f, 0.0f, 0.0f });
                        c.size = ReadV3(cj, "size", { 1.0f, 1.0f, 1.0f });
                        c.radius = cj.value("radius", 0.5f);
                        c.isTrigger = cj.value("isTrigger", false);
                        o.colliders.push_back(c);
                    }
                }
                if (j.contains("components")) {
                    for (const auto& cj : j["components"]) {
                        ComponentData c;
                        c.type = cj.value("type", std::string());
                        c.params = cj;
                        c.params.erase("type");
                        if (!c.type.empty()) o.components.push_back(std::move(c));
                    }
                }
                nextId_ = (std::max)(nextId_, o.id + 1);
                objects.push_back(std::move(o));
            }
            return true;
        }

    private:
        static nlohmann::json V3(const Vector3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }

        static Vector3 ReadV3(const nlohmann::json& j, const char* key, Vector3 def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 3) return def;
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        }

        uint32_t nextId_ = 1;
    };

} // namespace EGGEngine