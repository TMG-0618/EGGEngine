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

    // Scene-wide directional lighting used by SceneObjectManager for all placed models.
    struct SceneLightingData {
        Vector3 direction{ 0.0f, -1.0f, 0.0f };
        Vector4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
        float intensity = 1.0f;
        int mode = 1; // 0: Lambert, 1: Half-Lambert, 2: unlit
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
        SceneLightingData lighting;
        bool dirty = false;                     // 未保存の変更あり

        // 名前はモデルのファイル名から付ける。同じ名前が既にあれば末尾に 001, 002 … が付く
        uint32_t Add(const std::string& modelPath, const Vector3& position) {
            return AddNamed(std::filesystem::path(modelPath).stem().string(), modelPath, position);
        }

        // 名前を指定して追加する(同じ名前が既にあれば末尾に 001, 002 … が付く)。modelPath は空でもよい
        uint32_t AddNamed(const std::string& name, const std::string& modelPath, const Vector3& position, uint32_t parentId = 0) {
            SceneObjectData o;
            o.id = nextId_++;
            o.modelPath = modelPath;
            o.name = MakeUniqueName(name);
            o.translate = position;
            o.parentId = Find(parentId) ? parentId : 0;
            objects.push_back(std::move(o));
            dirty = true;
            return objects.back().id;
        }

        // シーン内でまだ使われていない名前を返す。
        //   "Cube" が無ければ "Cube"。あれば "Cube001", "Cube002" … の空いている最初の番号。
        //   "Cube001" のように既に番号付きの名前を渡した場合は、番号を外した "Cube" から数え直す。
        std::string MakeUniqueName(const std::string& desired) const {
            auto used = [this](const std::string& name) {
                for (const auto& o : objects) if (o.name == name) return true;
                return false;
            };
            if (desired.empty() || !used(desired)) return desired;

            std::string stem = desired;
            size_t digits = 0;
            while (digits < stem.size() && std::isdigit(static_cast<unsigned char>(stem[stem.size() - 1 - digits]))) ++digits;
            if (digits >= 3 && digits < stem.size()) stem.erase(stem.size() - digits);

            for (int number = 1; number < 100000; ++number) {
                char suffix[16];
                std::snprintf(suffix, sizeof(suffix), "%03d", number);
                const std::string candidate = stem + suffix;
                if (!used(candidate)) return candidate;
            }
            return desired;
        }

        // 同じ親を持つ兄弟の中で、順番を1つ前(direction < 0)/ 後ろ(direction > 0)へ動かす。
        // ヒエラルキーの並び順 = UI の重なり順(後ろにあるほど手前に描かれる)なので、その入れ替えに使う。
        // 端にいて動かせないときは false
        bool MoveAmongSiblings(uint32_t id, int direction) {
            size_t index = objects.size();
            for (size_t i = 0; i < objects.size(); ++i) {
                if (objects[i].id == id) { index = i; break; }
            }
            if (index >= objects.size() || direction == 0) return false;
            const uint32_t parentId = objects[index].parentId;
            if (direction < 0) {
                for (size_t i = index; i-- > 0;) {
                    if (objects[i].parentId != parentId) continue;
                    std::swap(objects[i], objects[index]);
                    dirty = true;
                    return true;
                }
            } else {
                for (size_t i = index + 1; i < objects.size(); ++i) {
                    if (objects[i].parentId != parentId) continue;
                    std::swap(objects[i], objects[index]);
                    dirty = true;
                    return true;
                }
            }
            return false;
        }

        // 自分と、親・その親… が全部有効なら true。
        // Play 中の描画・コンポーネント実行・当たり判定は、これが true のオブジェクトだけが対象
        // (親を無効にすれば、子もまとめて消える)
        bool IsActiveInHierarchy(const SceneObjectData& object) const {
            const SceneObjectData* current = &object;
            for (int guard = 0; guard < 64 && current; ++guard) {
                if (!current->active) return false;
                if (current->parentId == 0) return true;
                current = Find(current->parentId);
            }
            return true;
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

        // 複製する(子・孫も一緒に)。複製の名前は、末尾に 001, 002 … を付けて重複を避ける
        uint32_t Duplicate(uint32_t id) {
            const std::vector<uint32_t> created = CloneTree(id);
            if (created.empty()) return 0;
            if (SceneObjectData* root = Find(created.front())) {
                const std::string original = root->name;
                root->name.clear();                     // 自分自身を「使用中」に数えないため
                root->name = MakeUniqueName(original);
            }
            dirty = true;
            return created.front();
        }

        // Play 中の生成用: オブジェクトと子孫を丸ごと複製する(親子関係は複製同士で張り直す)。
        // 戻り値は新しい id の一覧(先頭が複製のルート)。元が無ければ空。
        std::vector<uint32_t> CloneTree(uint32_t id) {
            std::vector<uint32_t> created;
            if (!Find(id)) return created;
            std::vector<uint32_t> sources{ id };
            for (size_t i = 0; i < sources.size() && i < 4096; ++i) {
                for (const auto& o : objects) {
                    if (o.parentId == sources[i] && o.id != sources[i]) sources.push_back(o.id);
                }
            }
            std::vector<SceneObjectData> copies;     // objects への push_back 前に全部コピー(参照無効化対策)
            copies.reserve(sources.size());
            for (size_t i = 0; i < sources.size(); ++i) {
                SceneObjectData copy = *Find(sources[i]);
                copy.id = nextId_++;
                if (i > 0) {
                    for (size_t p = 0; p < i; ++p) {
                        if (sources[p] == copy.parentId) { copy.parentId = copies[p].id; break; }
                    }
                }
                copies.push_back(std::move(copy));
            }
            for (auto& copy : copies) {
                created.push_back(copy.id);
                objects.push_back(std::move(copy));
            }
            return created;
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
            root["lighting"] = {
                { "direction", V3(lighting.direction) },
                { "color", V4(lighting.color) },
                { "intensity", lighting.intensity },
                { "mode", lighting.mode }
            };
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
            lighting = SceneLightingData{};

            std::ifstream f(path);
            if (!f.is_open()) return false;
            json root = json::parse(f, nullptr, /*exceptions*/ false);
            if (root.is_discarded() || !root.contains("objects")) return false;

            if (root.contains("lighting") && root["lighting"].is_object()) {
                const auto& lj = root["lighting"];
                lighting.direction = ReadV3(lj, "direction", lighting.direction);
                lighting.color = ReadV4(lj, "color", lighting.color);
                lighting.intensity = lj.value("intensity", lighting.intensity);
                lighting.mode = lj.value("mode", lighting.mode);
                lighting.mode = (std::clamp)(lighting.mode, 0, 2);
            }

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
        static nlohmann::json V4(const Vector4& v) { return nlohmann::json::array({ v.x, v.y, v.z, v.w }); }

        static Vector3 ReadV3(const nlohmann::json& j, const char* key, Vector3 def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 3) return def;
            return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
        }

        static Vector4 ReadV4(const nlohmann::json& j, const char* key, Vector4 def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_array() || it->size() != 4) return def;
            return Vector4{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(), (*it)[3].get<float>() };
        }

        uint32_t nextId_ = 1;
    };

} // namespace EGGEngine
