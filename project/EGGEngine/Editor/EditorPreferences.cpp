#include "EGGEngine/Editor/EditorPreferences.h"

#include <filesystem>
#include <algorithm>
#include <fstream>

#include <externals/nlohmann/json.hpp>

namespace EGGEngine {

    namespace fs = std::filesystem;
    using json = nlohmann::json;

    namespace {
        json ToJson(const EditorPreferences::Rgb& c) { return json::array({ c.r, c.g, c.b }); }
        EditorPreferences::Rgb ReadRgb(const json& j, const char* key, EditorPreferences::Rgb fallback) {
            if (!j.contains(key) || !j[key].is_array() || j[key].size() < 3) return fallback;
            const json& a = j[key];
            auto f = [](const json& v, float d) { return v.is_number() ? (std::min)((std::max)(v.get<float>(), 0.0f), 1.0f) : d; };
            return { f(a[0], fallback.r), f(a[1], fallback.g), f(a[2], fallback.b) };
        }
    }

    EditorPreferences& EditorPreferences::Get() {
        static EditorPreferences instance;
        return instance;
    }

    std::string EditorPreferences::Path(const char* fileName) {
        return std::string(kDirectory) + "/" + fileName;
    }

    void EditorPreferences::EnsureDirectory() {
        std::error_code ec;
        fs::create_directories(kDirectory, ec);
    }

    void EditorPreferences::MigrateFile(const std::string& oldPath, const char* fileName) {
        std::error_code ec;
        const fs::path target(Path(fileName));
        if (fs::exists(target, ec) || !fs::exists(oldPath, ec)) return;
        EnsureDirectory();
        fs::copy_file(oldPath, target, fs::copy_options::skip_existing, ec);
    }

    void EditorPreferences::Load() {
        std::ifstream file(Path("EditorPreferences.json"));
        if (!file.is_open()) return;        // 無ければ初期値 (初めて開いた人)
        json root = json::parse(file, nullptr, false);
        if (!root.is_object()) return;
        theme_ = root.value("theme", std::string(kDefaultTheme));
        if (root.contains("custom") && root["custom"].is_object()) {
            const json& j = root["custom"];
            custom_.background = ReadRgb(j, "background", custom_.background);
            custom_.dark = ReadRgb(j, "dark", custom_.dark);
            custom_.accent = ReadRgb(j, "accent", custom_.accent);
            custom_.light = ReadRgb(j, "light", custom_.light);
        }
    }

    void EditorPreferences::Save() const {
        EnsureDirectory();
        json root;
        root["_note"] = "このPCだけのエディタ設定です (git には上げません)。Editor > Editor Settings で変えられます";
        root["theme"] = theme_;
        root["custom"] = {
            { "background", ToJson(custom_.background) },
            { "dark", ToJson(custom_.dark) },
            { "accent", ToJson(custom_.accent) },
            { "light", ToJson(custom_.light) } };
        std::ofstream file(Path("EditorPreferences.json"));
        if (file.is_open()) file << root.dump(4);
    }

    void EditorPreferences::SetCustomColors(const CustomColors& colors, bool save) {
        custom_ = colors;
        if (save) Save();
    }

    void EditorPreferences::SetTheme(const std::string& theme) {
        theme_ = theme;
        Save();
    }

} // namespace EGGEngine
