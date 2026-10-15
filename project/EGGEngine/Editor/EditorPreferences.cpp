#include "EGGEngine/Editor/EditorPreferences.h"

#include <filesystem>
#include <fstream>

#include <externals/nlohmann/json.hpp>

namespace EGGEngine {

    namespace fs = std::filesystem;
    using json = nlohmann::json;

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
    }

    void EditorPreferences::Save() const {
        EnsureDirectory();
        json root;
        root["_note"] = "このPCだけのエディタ設定です (git には上げません)。Editor > Editor Settings で変えられます";
        root["theme"] = theme_;
        std::ofstream file(Path("EditorPreferences.json"));
        if (file.is_open()) file << root.dump(4);
    }

    void EditorPreferences::SetTheme(const std::string& theme) {
        theme_ = theme;
        Save();
    }

} // namespace EGGEngine
