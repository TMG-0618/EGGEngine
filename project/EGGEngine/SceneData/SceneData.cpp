#include "EGGEngine/SceneData/SceneData.h"

namespace EGGEngine {

    uint32_t SceneData::AddNamed(const std::string& name, const std::string& modelPath, const Vector3& position, uint32_t parentId) {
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

    std::string SceneData::MakeUniqueName(const std::string& desired) const {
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

    bool SceneData::MoveAmongSiblings(uint32_t id, int direction) {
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

    bool SceneData::MoveToSiblingEdge(uint32_t id, bool toLast) {
        size_t index = objects.size();
        for (size_t i = 0; i < objects.size(); ++i) {
            if (objects[i].id == id) { index = i; break; }
        }
        if (index >= objects.size()) return false;
        const uint32_t parentId = objects[index].parentId;

        // 移動先: 一番後ろ (前) にいる兄弟の位置
        size_t target = index;
        if (toLast) {
            for (size_t i = index + 1; i < objects.size(); ++i) if (objects[i].parentId == parentId) target = i;
        } else {
            for (size_t i = index; i-- > 0;) if (objects[i].parentId == parentId) target = i;
        }
        if (target == index) return false;

        // 取り出して入れ直す (間にある他のオブジェクトの順番は変えない)
        SceneObjectData moving = std::move(objects[index]);
        objects.erase(objects.begin() + static_cast<std::ptrdiff_t>(index));
        // 後ろへ動かすときは、取り出した分だけ移動先が 1 つ前にずれる → target の位置に入れると、その兄弟のすぐ後ろになる
        objects.insert(objects.begin() + static_cast<std::ptrdiff_t>(target), std::move(moving));
        dirty = true;
        return true;
    }

    bool SceneData::IsActiveInHierarchy(const SceneObjectData& object) const {
        const SceneObjectData* current = &object;
        for (int guard = 0; guard < 64 && current; ++guard) {
            if (!current->active) return false;
            if (current->parentId == 0) return true;
            current = Find(current->parentId);
        }
        return true;
    }

    void SceneData::Remove(uint32_t id) {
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

    bool SceneData::IsDescendant(uint32_t id, uint32_t ancestor) const {
        for (int guard = 0; guard < 1024 && id != 0; ++guard) {
            const SceneObjectData* o = Find(id);
            if (!o) return false;
            id = o->parentId;
            if (id == ancestor) return true;
        }
        return false;
    }

    uint32_t SceneData::Duplicate(uint32_t id) {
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

    std::vector<uint32_t> SceneData::CloneTree(uint32_t id) {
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

    std::vector<SceneObjectData> SceneData::CopyTree(uint32_t id) const {
        std::vector<SceneObjectData> tree;
        const SceneObjectData* root = Find(id);
        if (!root) return tree;
        tree.push_back(*root);
        for (size_t i = 0; i < tree.size() && i < 4096; ++i) {
            for (const auto& o : objects) {
                if (o.parentId == tree[i].id && o.id != tree[i].id) tree.push_back(o);
            }
        }
        return tree;
    }

    std::vector<uint32_t> SceneData::PasteTree(const std::vector<SceneObjectData>& tree, uint32_t parentId) {
        std::vector<uint32_t> created;
        if (tree.empty()) return created;
        std::vector<SceneObjectData> copies = tree;
        for (size_t i = 0; i < copies.size(); ++i) {
            const uint32_t newId = nextId_++;
            // 子が指している親 (コピー元の id) を、新しい id に付け替える
            for (size_t c = i + 1; c < copies.size(); ++c) {
                if (tree[c].parentId == tree[i].id) copies[c].parentId = newId;
            }
            copies[i].id = newId;
        }
        copies.front().parentId = Find(parentId) ? parentId : 0;
        copies.front().name = MakeUniqueName(copies.front().name);
        for (auto& copy : copies) {
            created.push_back(copy.id);
            objects.push_back(std::move(copy));
        }
        dirty = true;
        return created;
    }

    size_t SceneData::FindIndex(uint32_t id) const {
        // 表で引く (添字の所の id が合っていれば、そのまま使える)
        if (auto it = findIndex_.find(id); it != findIndex_.end()) {
            const size_t index = it->second;
            if (index < objects.size() && objects[index].id == id) return index;
        }
        // 表が古い (足した・消した・並べ替えた) か、本当に無い : 前から探す。見つかったら表を作り直す
        for (size_t i = 0; i < objects.size(); ++i) {
            if (objects[i].id != id) continue;
            findIndex_.clear();
            findIndex_.reserve(objects.size() * 2);
            for (size_t k = 0; k < objects.size(); ++k) findIndex_[objects[k].id] = static_cast<uint32_t>(k);
            return i;
        }
        return kNotFound;
    }

    SceneObjectData* SceneData::Find(uint32_t id) {
        const size_t index = FindIndex(id);
        return index == kNotFound ? nullptr : &objects[index];
    }

    const SceneObjectData* SceneData::Find(uint32_t id) const {
        const size_t index = FindIndex(id);
        return index == kNotFound ? nullptr : &objects[index];
    }

    nlohmann::json SceneData::ToJson() const {
        using json = nlohmann::json;
        json root;
        root["version"] = 1;
        root["lighting"] = {
            { "enabled", lighting.enabled },
            { "direction", V3(lighting.direction) },
            { "color", V4(lighting.color) },
            { "intensity", lighting.intensity },
            { "mode", lighting.mode },
            { "minBrightness", lighting.minBrightness },
            { "specularMode", lighting.specularMode },
            { "shininess", lighting.shininess },
            { "voxel", { { "enabled", lighting.voxelEnabled }, { "size", lighting.voxelSize },
                         { "threshold", lighting.voxelThreshold }, { "lighting", lighting.voxelLighting } } }
        };
        root["environment"] = {
            { "source", environment.source },
            { "hdri", environment.hdri },
            { "skyZenith", V4(environment.skyZenith) },
            { "skyHorizon", V4(environment.skyHorizon) },
            { "ground", V4(environment.ground) },
            { "sunInSky", environment.sunInSky },
            { "sunSize", environment.sunSize },
            { "sunIntensity", environment.sunIntensity },
            { "diffuseIntensity", environment.diffuseIntensity },
            { "specularIntensity", environment.specularIntensity },
            { "rotation", environment.rotation },
            { "background", environment.background },
            { "skyboxIntensity", environment.skyboxIntensity },
            { "skyboxBlur", environment.skyboxBlur },
            { "exposure", environment.exposure },
            { "tonemap", environment.tonemap }
        };
        root["shadows"] = {
            { "enabled", shadows.enabled },
            { "resolution", shadows.resolution },
            { "distance", shadows.distance },
            { "strength", shadows.strength },
            { "softness", shadows.softness },
            { "depthBias", shadows.depthBias },
            { "normalBias", shadows.normalBias },
            { "directional", shadows.directional },
            { "spotResolution", shadows.spotResolution },
            { "pointResolution", shadows.pointResolution },
            { "localDepthBias", shadows.localDepthBias },
            { "localNormalBias", shadows.localNormalBias }
        };
        {
            const ScenePostProcessData& p = postProcess;
            root["postProcess"] = {
                { "enabled", p.enabled },
                { "bloom", p.bloom },
                { "bloomIntensity", p.bloomIntensity },
                { "bloomThreshold", p.bloomThreshold },
                { "bloomSoftKnee", p.bloomSoftKnee },
                { "bloomScatter", p.bloomScatter },
                { "bloomTint", V4(p.bloomTint) },
                { "temperature", p.temperature },
                { "tint", p.tint },
                { "contrast", p.contrast },
                { "saturation", p.saturation },
                { "colorFilter", V4(p.colorFilter) },
                { "lift", V3(p.lift) },
                { "gamma", V3(p.gamma) },
                { "gain", V3(p.gain) },
                { "vignetteIntensity", p.vignetteIntensity },
                { "vignetteSmoothness", p.vignetteSmoothness },
                { "grain", p.grain }
            };
        }
        root["objects"] = json::array();
        for (const auto& o : objects) {
            json colliders = json::array();
            for (const auto& c : o.colliders) {
                colliders.push_back({
                    { "type", c.type },
                    { "center", V3(c.center) },
                    { "size", V3(c.size) },
                    { "radius", c.radius },
                    { "height", c.height },
                    { "direction", c.direction },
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
                { "rotate", V3(o.GetEulerDegrees()) },     // 読みやすさと古い版のため (度)
                { "rotation", json::array({ o.rotation.x, o.rotation.y, o.rotation.z, o.rotation.w }) },     // 本体 (クォータニオン)
                { "scale", V3(o.scale) },
                { "colliders", colliders },
                { "components", components },
                { "parent", o.parentId },
                { "tag", o.tag },
                { "active", o.active },
                { "castShadows", o.castShadows },
                { "receiveShadows", o.receiveShadows } });
        }
        return root;
    }

    bool SceneData::SaveToFile(const std::string& path) {
        const nlohmann::json root = ToJson();
        std::filesystem::path p(path);
        std::error_code ec;
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p);
        if (!f.is_open()) return false;
        f << root.dump(4);
        dirty = false;
        return true;
    }

    bool SceneData::LoadFromFile(const std::string& path) {
        using json = nlohmann::json;
        objects.clear();
        nextId_ = 1;
        dirty = false;
        lighting = SceneLightingData{};
        environment = SceneEnvironmentData{};
        shadows = SceneShadowData{};
        postProcess = ScenePostProcessData{};

        std::ifstream f(path);
        if (!f.is_open()) return false;
        json root = json::parse(f, nullptr, /*exceptions*/ false);
        if (root.is_discarded() || !root.contains("objects")) return false;

        if (root.contains("lighting") && root["lighting"].is_object()) {
            const auto& lj = root["lighting"];
            lighting.enabled = lj.value("enabled", lighting.enabled);
            lighting.direction = ReadV3(lj, "direction", lighting.direction);
            lighting.color = ReadV4(lj, "color", lighting.color);
            lighting.intensity = lj.value("intensity", lighting.intensity);
            lighting.mode = lj.value("mode", lighting.mode);
            lighting.mode = (std::clamp)(lighting.mode, 0, 2);
            lighting.minBrightness = (std::clamp)(lj.value("minBrightness", lighting.minBrightness), 0.0f, 1.0f);
            lighting.specularMode = (std::clamp)(lj.value("specularMode", lighting.specularMode), 0, 2);
            lighting.shininess = (std::max)(lj.value("shininess", lighting.shininess), 1.0f);
            if (lj.contains("voxel") && lj["voxel"].is_object()) {
                const auto& vj = lj["voxel"];
                lighting.voxelEnabled = vj.value("enabled", lighting.voxelEnabled);
                lighting.voxelSize = (std::max)(vj.value("size", lighting.voxelSize), 0.01f);
                lighting.voxelThreshold = (std::clamp)(vj.value("threshold", lighting.voxelThreshold), 0.0f, 1.0f);
                lighting.voxelLighting = vj.value("lighting", lighting.voxelLighting);
            }
        }

        if (root.contains("environment") && root["environment"].is_object()) {
            const auto& ej = root["environment"];
            SceneEnvironmentData& e = environment;
            e.source = ej.value("source", e.source);
            e.hdri = ej.value("hdri", e.hdri);
            e.skyZenith = ReadV4(ej, "skyZenith", e.skyZenith);
            e.skyHorizon = ReadV4(ej, "skyHorizon", e.skyHorizon);
            e.ground = ReadV4(ej, "ground", e.ground);
            e.sunInSky = ej.value("sunInSky", e.sunInSky);
            e.sunSize = (std::clamp)(ej.value("sunSize", e.sunSize), 0.1f, 20.0f);
            e.sunIntensity = (std::max)(ej.value("sunIntensity", e.sunIntensity), 0.0f);
            e.diffuseIntensity = (std::max)(ej.value("diffuseIntensity", e.diffuseIntensity), 0.0f);
            e.specularIntensity = (std::max)(ej.value("specularIntensity", e.specularIntensity), 0.0f);
            e.rotation = ej.value("rotation", e.rotation);
            e.background = ej.value("background", e.background);
            e.skyboxIntensity = (std::max)(ej.value("skyboxIntensity", e.skyboxIntensity), 0.0f);
            e.skyboxBlur = (std::clamp)(ej.value("skyboxBlur", e.skyboxBlur), 0.0f, 1.0f);
            e.exposure = (std::clamp)(ej.value("exposure", e.exposure), -10.0f, 10.0f);
            e.tonemap = ej.value("tonemap", e.tonemap);
        }

        if (root.contains("shadows") && root["shadows"].is_object()) {
            const auto& sj = root["shadows"];
            SceneShadowData& s = shadows;
            s.enabled = sj.value("enabled", s.enabled);
            s.resolution = sj.value("resolution", s.resolution);
            s.resolution = s.resolution <= 1024 ? 1024 : (s.resolution <= 2048 ? 2048 : 4096);
            s.distance = (std::clamp)(sj.value("distance", s.distance), 1.0f, 1000.0f);
            s.strength = (std::clamp)(sj.value("strength", s.strength), 0.0f, 1.0f);
            s.softness = (std::clamp)(sj.value("softness", s.softness), 0.0f, 8.0f);
            s.depthBias = (std::clamp)(sj.value("depthBias", s.depthBias), 0.0f, 0.1f);
            s.normalBias = (std::clamp)(sj.value("normalBias", s.normalBias), 0.0f, 10.0f);
            s.directional = sj.value("directional", s.directional);
            s.spotResolution = sj.value("spotResolution", s.spotResolution);
            s.spotResolution = s.spotResolution <= 512 ? 512 : (s.spotResolution <= 1024 ? 1024 : 2048);
            s.pointResolution = sj.value("pointResolution", s.pointResolution);
            s.pointResolution = s.pointResolution <= 256 ? 256 : (s.pointResolution <= 512 ? 512 : 1024);
            s.localDepthBias = (std::clamp)(sj.value("localDepthBias", s.localDepthBias), 0.0f, 0.05f);
            s.localNormalBias = (std::clamp)(sj.value("localNormalBias", s.localNormalBias), 0.0f, 10.0f);
        }

        if (root.contains("postProcess") && root["postProcess"].is_object()) {
            const auto& pj = root["postProcess"];
            ScenePostProcessData& p = postProcess;
            p.enabled = pj.value("enabled", p.enabled);
            p.bloom = pj.value("bloom", p.bloom);
            p.bloomIntensity = (std::clamp)(pj.value("bloomIntensity", p.bloomIntensity), 0.0f, 10.0f);
            p.bloomThreshold = (std::clamp)(pj.value("bloomThreshold", p.bloomThreshold), 0.0f, 10.0f);
            p.bloomSoftKnee = (std::clamp)(pj.value("bloomSoftKnee", p.bloomSoftKnee), 0.0f, 1.0f);
            p.bloomScatter = (std::clamp)(pj.value("bloomScatter", p.bloomScatter), 0.0f, 1.0f);
            p.bloomTint = ReadV4(pj, "bloomTint", p.bloomTint);
            p.temperature = (std::clamp)(pj.value("temperature", p.temperature), -1.0f, 1.0f);
            p.tint = (std::clamp)(pj.value("tint", p.tint), -1.0f, 1.0f);
            p.contrast = (std::clamp)(pj.value("contrast", p.contrast), -1.0f, 1.0f);
            p.saturation = (std::clamp)(pj.value("saturation", p.saturation), -1.0f, 1.0f);
            p.colorFilter = ReadV4(pj, "colorFilter", p.colorFilter);
            p.lift = ReadV3(pj, "lift", p.lift);
            p.gamma = ReadV3(pj, "gamma", p.gamma);
            p.gain = ReadV3(pj, "gain", p.gain);
            p.vignetteIntensity = (std::clamp)(pj.value("vignetteIntensity", p.vignetteIntensity), 0.0f, 1.0f);
            p.vignetteSmoothness = (std::clamp)(pj.value("vignetteSmoothness", p.vignetteSmoothness), 0.0f, 1.0f);
            p.grain = (std::clamp)(pj.value("grain", p.grain), 0.0f, 1.0f);
        }

        for (const auto& j : root["objects"]) {
            SceneObjectData o;
            o.id = j.value("id", nextId_);
            o.name = j.value("name", std::string("Object"));
            o.modelPath = j.value("model", std::string());
            o.translate = ReadV3(j, "translate", { 0.0f, 0.0f, 0.0f });
            // 回転 : "rotation" (クォータニオン [x, y, z, w]) が本体。古いシーンは "rotate" (度) だけなので、そこから作る
            o.SetEulerDegrees(ReadV3(j, "rotate", { 0.0f, 0.0f, 0.0f }));
            if (j.contains("rotation") && j["rotation"].is_array() && j["rotation"].size() == 4) {
                const json& q = j["rotation"];
                bool numbers = true;
                for (const auto& v : q) numbers = numbers && v.is_number();
                if (numbers) {
                    const Quaternion rotation(q[0].get<float>(), q[1].get<float>(), q[2].get<float>(), q[3].get<float>());
                    if (!Quaternion::SameRotation(rotation, o.rotation)) o.SetRotation(rotation);     // 角度と違うときはクォータニオンを信じる
                    else o.rotation = Quaternion::Normalize(rotation);
                }
            }
            o.scale = ReadV3(j, "scale", { 1.0f, 1.0f, 1.0f });
            o.parentId = j.value("parent", 0u);
            o.tag = j.value("tag", std::string());
            o.active = j.value("active", true);
            o.castShadows = j.value("castShadows", true);
            o.receiveShadows = j.value("receiveShadows", true);
            if (j.contains("colliders")) {
                for (const auto& cj : j["colliders"]) {
                    ColliderData c;
                    c.type = cj.value("type", std::string("AABB"));
                    c.center = ReadV3(cj, "center", { 0.0f, 0.0f, 0.0f });
                    c.size = ReadV3(cj, "size", { 1.0f, 1.0f, 1.0f });
                    c.radius = cj.value("radius", 0.5f);
                    c.height = cj.value("height", 2.0f);
                    c.direction = cj.value("direction", 1);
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

    Vector3 SceneData::ReadV3(const nlohmann::json& j, const char* key, Vector3 def) {
        auto it = j.find(key);
        if (it == j.end() || !it->is_array() || it->size() != 3) return def;
        return Vector3{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
    }

    Vector4 SceneData::ReadV4(const nlohmann::json& j, const char* key, Vector4 def) {
        auto it = j.find(key);
        if (it == j.end() || !it->is_array() || it->size() != 4) return def;
        return Vector4{ (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(), (*it)[3].get<float>() };
    }

} // namespace EGGEngine
