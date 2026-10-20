#pragma once
// ============================================================
// ProjectSettings : プロジェクト全体の設定(resources/ProjectSettings.json)
//   エディタのメニューバー「Project」→「Project Settings...」で編集する。Release でも読み込む。
//
//   startScene             : exe / Release ビルドで最初に開くシーンの名前(空 = 未設定。main.cpp の指定を使う)
//   startScenePath         : startScene がデータシーン(*.scene.json)の場合のファイル
//   useStartSceneInEditor  : true なら、エディタ(Debug ビルド)の起動時も startScene から始める
//   bootScreen             : 起動画面 (別ウィンドウ) の設定 (BootSplash.h)
//   loadingScreen          : ローディング画面の設定      (EngineScreens.h)
// ============================================================
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>

namespace EGGEngine {

    // 起動画面
    //   エディタ (Debug)  : ゲームのウィンドウとは別の小さいウィンドウで、準備の進み具合をゲージで見せる (BootSplash.h)。
    //                       終わったら「Complete!」と出して閉じ、ゲームのウィンドウが出る
    //   Release (exe)     : 真っ暗な画面で卵が割れて「EGG ENGINE」が出る起動演出 → 暗転が明けてゲーム (EngineScreens.h)
    struct BootScreenSettings {
        bool enabled = true;                        // Release の起動演出 / エディタの起動画面を使う
        bool showInEditor = true;                   // エディタ (Debug) の起動時も、別ウィンドウの起動画面を出すか
        std::string logo = "resources/engine/EGGEngineLogo.png";
        float background[4] = { 0.06f, 0.06f, 0.07f, 1.0f };   // 背景 (Release の暗転とエディタの起動画面で同じ色)
        float accent[4] = { 1.0f, 0.62f, 0.2f, 1.0f };    // ゲージと「Complete!」の色
        float completeHold = 0.6f;                  // 「Complete!」を見せる秒数
        float fadeOut = 0.6f;                       // Release : ロゴが消えた後、暗転が明けてゲーム画面が出るまでの秒数
    };

    // ローディング画面 : シーンを切り替えるとき、読み込みに時間がかかったら出す
    struct LoadingScreenSettings {
        bool enabled = true;
        bool showInEditor = true;                   // エディタでシーンを切り替えるときも出すか
        float showDelay = 0.2f;                     // この秒数より早く読み終わったら出さない (一瞬だけ出てちらつかないように)
        float fadeOut = 0.3f;                       // 読み終わってから消えるまでの秒数
        std::string image;                          // 背景の画像 (空 = background の色)
        float background[4] = { 0.04f, 0.04f, 0.06f, 1.0f };
        std::string text = "Now Loading";
        float textColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        float accent[4] = { 1.0f, 0.62f, 0.2f, 1.0f };   // くるくる回る印と、進み具合のバーの色
        bool showSpinner = true;
        bool showProgress = true;                   // 進み具合のバー (2 回目からは、前に読んだ数から割合を出す)
        std::vector<std::string> tips;              // 読み込み中に 1 つ選んで出す文 (ヒントなど)。空なら出さない
    };

    struct ProjectSettings {
        static constexpr const char* kFilePath = "resources/ProjectSettings.json";

        std::string startScene;
        std::string startScenePath;
        bool useStartSceneInEditor = false;
        BootScreenSettings bootScreen;
        LoadingScreenSettings loadingScreen;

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

            auto readBool = [](const nlohmann::json& j, const char* key, bool& out) {
                const auto i = j.find(key); if (i != j.end() && i->is_boolean()) out = i->get<bool>();
            };
            auto readFloat = [](const nlohmann::json& j, const char* key, float& out) {
                const auto i = j.find(key); if (i != j.end() && i->is_number()) out = i->get<float>();
            };
            auto readText = [](const nlohmann::json& j, const char* key, std::string& out) {
                const auto i = j.find(key); if (i != j.end() && i->is_string()) out = i->get<std::string>();
            };
            auto readColor = [](const nlohmann::json& j, const char* key, float* out) {
                const auto i = j.find(key);
                if (i == j.end() || !i->is_array()) return;
                for (size_t k = 0; k < 4 && k < i->size(); ++k) if ((*i)[k].is_number()) out[k] = (*i)[k].get<float>();
            };
            if (const auto b = root.find("bootScreen"); b != root.end() && b->is_object()) {
                BootScreenSettings& s = settings.bootScreen;
                readBool(*b, "enabled", s.enabled);
                readBool(*b, "showInEditor", s.showInEditor);
                readText(*b, "logo", s.logo);
                readColor(*b, "background", s.background);
                readColor(*b, "accent", s.accent);
                readFloat(*b, "completeHold", s.completeHold);
                readFloat(*b, "fadeOut", s.fadeOut);
            }
            if (const auto l = root.find("loadingScreen"); l != root.end() && l->is_object()) {
                LoadingScreenSettings& s = settings.loadingScreen;
                readBool(*l, "enabled", s.enabled);
                readBool(*l, "showInEditor", s.showInEditor);
                readFloat(*l, "showDelay", s.showDelay);
                readFloat(*l, "fadeOut", s.fadeOut);
                readText(*l, "image", s.image);
                readColor(*l, "background", s.background);
                readText(*l, "text", s.text);
                readColor(*l, "textColor", s.textColor);
                readColor(*l, "accent", s.accent);
                readBool(*l, "showSpinner", s.showSpinner);
                readBool(*l, "showProgress", s.showProgress);
                if (const auto t = l->find("tips"); t != l->end() && t->is_array()) {
                    s.tips.clear();
                    for (const auto& tip : *t) if (tip.is_string()) s.tips.push_back(tip.get<std::string>());
                }
            }
            return settings;
        }

        bool Save() const {
            nlohmann::json root;
            root["startScene"] = startScene;
            root["startScenePath"] = startScenePath;
            root["useStartSceneInEditor"] = useStartSceneInEditor;
            auto color = [](const float* c) { return nlohmann::json::array({ c[0], c[1], c[2], c[3] }); };
            {
                const BootScreenSettings& s = bootScreen;
                nlohmann::json& b = root["bootScreen"];
                b["enabled"] = s.enabled;
                b["showInEditor"] = s.showInEditor;
                b["logo"] = s.logo;
                b["background"] = color(s.background);
                b["accent"] = color(s.accent);
                b["completeHold"] = s.completeHold;
                b["fadeOut"] = s.fadeOut;
            }
            {
                const LoadingScreenSettings& s = loadingScreen;
                nlohmann::json& l = root["loadingScreen"];
                l["enabled"] = s.enabled;
                l["showInEditor"] = s.showInEditor;
                l["showDelay"] = s.showDelay;
                l["fadeOut"] = s.fadeOut;
                l["image"] = s.image;
                l["background"] = color(s.background);
                l["text"] = s.text;
                l["textColor"] = color(s.textColor);
                l["accent"] = color(s.accent);
                l["showSpinner"] = s.showSpinner;
                l["showProgress"] = s.showProgress;
                l["tips"] = s.tips;
            }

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
