#pragma once
// ============================================================
// ProjectSettings : プロジェクト全体の設定(resources/ProjectSettings.json)
//   エディタのメニューバー「Project」→「Project Settings...」で編集する。Release でも読み込む。
//
//   startScene             : exe / Release ビルドで最初に開くシーンの名前(空 = 未設定。main.cpp の指定を使う)
//   startScenePath         : startScene がデータシーン(*.scene.json)の場合のファイル
//   useStartSceneInEditor  : true なら、エディタ(Debug ビルド)の起動時も startScene から始める
// ============================================================
#include <filesystem>
#include <fstream>
#include <string>
#include <externals/nlohmann/json.hpp>

namespace EGGEngine {

    struct ProjectSettings {
        static constexpr const char* kFilePath = "resources/ProjectSettings.json";

        std::string startScene;
        std::string startScenePath;
        bool useStartSceneInEditor = false;

        // 現在の設定(最初に呼ばれたときにファイルから読む)
        static ProjectSettings& Get() {
            static ProjectSettings settings = Load();
            return settings;
        }

        // ファイルが無い / 壊れている場合は、すべて初期値
        static ProjectSettings Load() {
            ProjectSettings settings;
            std::ifstream file(kFilePath);
            if (!file.is_open()) return settings;
            const nlohmann::json root = nlohmann::json::parse(file, nullptr, /*exceptions*/ false);
            if (!root.is_object()) return settings;
            auto readString = [&root](const char* key, std::string& out) {
                const auto it = root.find(key);
                if (it != root.end() && it->is_string()) out = it->get<std::string>();
            };
            readString("startScene", settings.startScene);
            readString("startScenePath", settings.startScenePath);
            const auto it = root.find("useStartSceneInEditor");
            if (it != root.end() && it->is_boolean()) settings.useStartSceneInEditor = it->get<bool>();
            return settings;
        }

        bool Save() const {
            nlohmann::json root;
            root["startScene"] = startScene;
            root["startScenePath"] = startScenePath;
            root["useStartSceneInEditor"] = useStartSceneInEditor;

            const std::filesystem::path path(kFilePath);
            std::error_code ec;
            if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
            std::ofstream file(path);
            if (!file.is_open()) return false;
            file << root.dump(4);
            return true;
        }
    };

} // namespace EGGEngine
