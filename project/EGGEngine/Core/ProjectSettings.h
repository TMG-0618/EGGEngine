#pragma once
// ============================================================
// ProjectSettings : プロジェクト全体の設定(resources/ProjectSettings/ProjectSettings.json)
//   (前の置き場所 resources/ProjectSettings.json しか無ければ、そちらを読む。保存は新しい場所)
//   エディタのメニューバー「Project」→「Project Settings...」で編集する。Release でも読み込む。
//
//   startScene             : exe / Release ビルドで最初に開くシーンの名前(空 = 未設定。シーンデータの最初の物を開く)
//   startScenePath         : startScene がデータシーン(*.scene.json)の場合のファイル
//   useStartSceneInEditor  : true なら、エディタ(Debug ビルド)の起動時も startScene から始める
//   bootScreen             : 起動画面 (別ウィンドウ) の設定 (BootSplash.h)
//     preScreens           : エンブレム (卵 / 3D ロゴ) の前に出す画面 (最大 3 つ。「このゲームはキーボード・パッドで遊べます」など)
//   loadingScreen          : ローディング画面の設定      (EngineScreens.h)
//   launcherPreviewImage   : ランチャーでこのプロジェクトにカーソルを合わせたときの画像 (resources 以下。空 = 自動)
//                            自動 : Start Scene を Play したときの最初の画面 (ゲーム用カメラの最初の位置・向き) を
//                            kAutoPreviewPath に撮っておく (LauncherPreview.h)
//   appIcon                : exe とウィンドウのアイコンにする画像 (.png / .ico / .jpg。正方形がよい。空 = Windows の既定)
//                            ウィンドウ : 起動時に付ける (AppIcon.h)。exe のファイル : パッケージ化のときに書き込む
// ============================================================
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <externals/nlohmann/json.hpp>

#include "EGGEngine/Core/ProjectPaths.h"

namespace EGGEngine {

    // ============================================================
    // エンブレムの前に出す画面 (Release の起動演出の前。EngineScreens.h)
    //   フェードイン → 見せる → フェードアウト。文字と 3D モデルを置ける
    //   エディタ : Project Settings の Boot Screen →「エンブレム前の演出を編集...」(別ウィンドウ) で作る・プレビューする
    // ============================================================
    struct BootPreScreenText {
        std::string text = "このゲームは\nキーボード・ゲームパッドのどちらでも遊べます";
        std::string fontFile;                       // フォントファイル (空 = font の名前で)
        std::string font = "Yu Gothic UI";
        float position[2] = { 640.0f, 360.0f };     // 画面の位置 (1280 x 720。文字の中心)
        float size = 40.0f;                         // 文字の高さ (ピクセル)
        bool bold = false;
        int align = 1;                              // 複数行の行揃え (0 = 左, 1 = 中央, 2 = 右)
        float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    };
    struct BootPreScreenModel {
        std::string model;                          // モデルのファイル (.obj / .fbx など。resources 以下)
        float position[3] = { 0.0f, 0.0f, 0.0f };
        float rotation[3] = { 0.0f, 0.0f, 0.0f };   // 度
        float scale = 1.0f;
        float spin = 0.0f;                          // Y 軸まわりに回す速さ (度 / 秒。0 = 回さない)
        float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    };
    struct BootPreScreen {
        std::string name = "Notice";
        bool enabled = true;
        float fadeIn = 1.0f;                        // フェードイン (秒)
        float hold = 1.0f;                          // 見せる (秒)
        float fadeOut = 1.0f;                       // フェードアウト (秒)
        bool skippable = true;                      // キー / クリック / パッドのボタンで、フェードアウトまで飛ばせる
        float background[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        std::string image;                          // 背景の画像 (空 = background の色。画像には background の色を掛ける)
        std::vector<BootPreScreenText> texts;
        std::vector<BootPreScreenModel> models;
        float cameraPosition[3] = { 0.0f, 1.0f, -6.0f };   // モデルを映すカメラ
        float cameraTarget[3] = { 0.0f, 0.0f, 0.0f };
        float cameraFov = 0.45f;                    // 縦の画角 (ラジアン)
        float lightDirection[3] = { 0.3f, -1.0f, 0.6f };
        float lightIntensity = 1.0f;
        float lightAmbient = 0.25f;                 // 光の当たらない面の明るさ (0 〜 1)
        float Length() const { return fadeIn + hold + fadeOut; }
    };

    // 起動画面
    //   エディタ (Debug)  : ゲームのウィンドウとは別の小さいウィンドウで、準備の進み具合をゲージで見せる (BootSplash.h)。
    //                       終わったら「Complete!」と出して閉じ、ゲームのウィンドウが出る
    //   Release (exe)     : 真っ暗な画面で卵が割れて「EGG ENGINE」が出る起動演出 → 暗転が明けてゲーム (EngineScreens.h)
    struct BootScreenSettings {
        bool enabled = true;                        // Release の起動演出 / エディタの起動画面を使う
        bool showInEditor = true;                   // エディタ (Debug) の起動時も、別ウィンドウの起動画面を出すか
        std::string logo = "EngineResources/Textures/Logo/EGGEngineLogo.png";
        float background[4] = { 0.06f, 0.06f, 0.07f, 1.0f };   // 背景 (Release の暗転とエディタの起動画面で同じ色)
        float accent[4] = { 1.0f, 0.62f, 0.2f, 1.0f };    // ゲージと「Complete!」の色
        float completeHold = 0.6f;                  // 「Complete!」を見せる秒数
        float fadeOut = 0.6f;                       // Release : ロゴが消えた後、暗転が明けてゲーム画面が出るまでの秒数
        bool skippable = true;                      // Release : キー / クリック / パッドのボタンで、エンブレムの演出を飛ばせる
        static constexpr int kMaxPreScreens = 3;
        std::vector<BootPreScreen> preScreens;      // エンブレムの前に出す画面 (上から順に。最大 kMaxPreScreens)
    };

    // エンブレムの前の画面の読み書き (ProjectSettings::Load / Save から使う)
    namespace ProjectSettingsJson {
        inline void ReadFloats(const nlohmann::json& j, const char* key, float* out, size_t count) {
            const auto i = j.find(key);
            if (i == j.end()) return;
            if (count == 1 && i->is_number()) { out[0] = i->get<float>(); return; }
            if (!i->is_array()) return;
            for (size_t k = 0; k < count && k < i->size(); ++k) if ((*i)[k].is_number()) out[k] = (*i)[k].get<float>();
        }
        inline void ReadString(const nlohmann::json& j, const char* key, std::string& out) {
            const auto i = j.find(key); if (i != j.end() && i->is_string()) out = i->get<std::string>();
        }
        inline void ReadBool(const nlohmann::json& j, const char* key, bool& out) {
            const auto i = j.find(key); if (i != j.end() && i->is_boolean()) out = i->get<bool>();
        }
        inline nlohmann::json Floats(const float* v, size_t count) {
            nlohmann::json a = nlohmann::json::array();
            for (size_t k = 0; k < count; ++k) a.push_back(v[k]);
            return a;
        }
        inline BootPreScreen ReadPreScreen(const nlohmann::json& j) {
            BootPreScreen s;
            s.texts.clear();
            ReadString(j, "name", s.name);
            ReadBool(j, "enabled", s.enabled);
            ReadFloats(j, "fadeIn", &s.fadeIn, 1);
            ReadFloats(j, "hold", &s.hold, 1);
            ReadFloats(j, "fadeOut", &s.fadeOut, 1);
            ReadBool(j, "skippable", s.skippable);
            ReadFloats(j, "background", s.background, 4);
            ReadString(j, "image", s.image);
            ReadFloats(j, "cameraPosition", s.cameraPosition, 3);
            ReadFloats(j, "cameraTarget", s.cameraTarget, 3);
            ReadFloats(j, "cameraFov", &s.cameraFov, 1);
            ReadFloats(j, "lightDirection", s.lightDirection, 3);
            ReadFloats(j, "lightIntensity", &s.lightIntensity, 1);
            ReadFloats(j, "lightAmbient", &s.lightAmbient, 1);
            if (const auto t = j.find("texts"); t != j.end() && t->is_array()) {
                for (const auto& e : *t) {
                    if (!e.is_object()) continue;
                    BootPreScreenText text;
                    ReadString(e, "text", text.text);
                    ReadString(e, "fontFile", text.fontFile);
                    ReadString(e, "font", text.font);
                    ReadFloats(e, "position", text.position, 2);
                    ReadFloats(e, "size", &text.size, 1);
                    ReadBool(e, "bold", text.bold);
                    if (const auto a = e.find("align"); a != e.end() && a->is_number_integer()) text.align = a->get<int>();
                    ReadFloats(e, "color", text.color, 4);
                    s.texts.push_back(text);
                }
            }
            if (const auto m = j.find("models"); m != j.end() && m->is_array()) {
                for (const auto& e : *m) {
                    if (!e.is_object()) continue;
                    BootPreScreenModel model;
                    ReadString(e, "model", model.model);
                    ReadFloats(e, "position", model.position, 3);
                    ReadFloats(e, "rotation", model.rotation, 3);
                    ReadFloats(e, "scale", &model.scale, 1);
                    ReadFloats(e, "spin", &model.spin, 1);
                    ReadFloats(e, "color", model.color, 4);
                    s.models.push_back(model);
                }
            }
            return s;
        }
        inline nlohmann::json WritePreScreen(const BootPreScreen& s) {
            nlohmann::json j;
            j["name"] = s.name;
            j["enabled"] = s.enabled;
            j["fadeIn"] = s.fadeIn;
            j["hold"] = s.hold;
            j["fadeOut"] = s.fadeOut;
            j["skippable"] = s.skippable;
            j["background"] = Floats(s.background, 4);
            j["image"] = s.image;
            j["cameraPosition"] = Floats(s.cameraPosition, 3);
            j["cameraTarget"] = Floats(s.cameraTarget, 3);
            j["cameraFov"] = s.cameraFov;
            j["lightDirection"] = Floats(s.lightDirection, 3);
            j["lightIntensity"] = s.lightIntensity;
            j["lightAmbient"] = s.lightAmbient;
            nlohmann::json texts = nlohmann::json::array();
            for (const BootPreScreenText& t : s.texts) {
                texts.push_back({ { "text", t.text }, { "fontFile", t.fontFile }, { "font", t.font },
                    { "position", Floats(t.position, 2) }, { "size", t.size }, { "bold", t.bold }, { "align", t.align },
                    { "color", Floats(t.color, 4) } });
            }
            j["texts"] = texts;
            nlohmann::json models = nlohmann::json::array();
            for (const BootPreScreenModel& m : s.models) {
                models.push_back({ { "model", m.model }, { "position", Floats(m.position, 3) }, { "rotation", Floats(m.rotation, 3) },
                    { "scale", m.scale }, { "spin", m.spin }, { "color", Floats(m.color, 4) } });
            }
            j["models"] = models;
            return j;
        }
    }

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
        static constexpr const char* kFilePath = "resources/ProjectSettings/ProjectSettings.json";
        static constexpr const char* kOldFilePath = "resources/ProjectSettings.json";     // 前の置き場所

        static constexpr const char* kAutoPreviewPath = "Library/LauncherPreview.png";     // 自動のプレビュー (人それぞれ。git に上げない)

        std::string startScene;
        std::string startScenePath;
        bool useStartSceneInEditor = false;
        std::string launcherPreviewImage;
        std::string appIcon;
        // 書き出したゲーム (exe) のウィンドウのタイトル (タイトルバー)。空なら main.cpp の EGGEngine::Initialize の名前のまま。
        // パッケージ化のウィンドウで決め、書き出した ProjectSettings.json にだけ書く (エディタは「EGGEngine - プロジェクト名」のまま)
        std::string windowTitle;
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
            if (!file.is_open()) file.open(kOldFilePath);
            if (!file.is_open()) return settings;
            const nlohmann::json root = nlohmann::json::parse(file, nullptr, /*exceptions*/ false);
            if (!root.is_object()) return settings;
            auto readString = [&root](const char* key, std::string& out) {
                const auto it = root.find(key);
                if (it != root.end() && it->is_string()) out = it->get<std::string>();
            };
            readString("startScene", settings.startScene);
            readString("startScenePath", settings.startScenePath);
            readString("launcherPreviewImage", settings.launcherPreviewImage);
            readString("appIcon", settings.appIcon);
            readString("windowTitle", settings.windowTitle);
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
                s.logo = ProjectPaths::MapLegacyPath(s.logo);       // 前の版の resources/engine/... も読める
                readColor(*b, "background", s.background);
                readColor(*b, "accent", s.accent);
                readFloat(*b, "completeHold", s.completeHold);
                readFloat(*b, "fadeOut", s.fadeOut);
                readBool(*b, "skippable", s.skippable);
                if (const auto p = b->find("preScreens"); p != b->end() && p->is_array()) {
                    s.preScreens.clear();
                    for (const auto& screen : *p) {
                        if (!screen.is_object()) continue;
                        if (static_cast<int>(s.preScreens.size()) >= BootScreenSettings::kMaxPreScreens) break;
                        s.preScreens.push_back(ProjectSettingsJson::ReadPreScreen(screen));
                    }
                }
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

        bool Save() const { return SaveTo(kFilePath); }

        // 別の場所に保存する (パッケージ化で、書き出したゲームの ProjectSettings.json を作るときなど)
        bool SaveTo(const std::filesystem::path& path) const {
            nlohmann::json root;
            root["startScene"] = startScene;
            root["startScenePath"] = startScenePath;
            root["useStartSceneInEditor"] = useStartSceneInEditor;
            root["launcherPreviewImage"] = launcherPreviewImage;
            root["appIcon"] = appIcon;
            if (!windowTitle.empty()) root["windowTitle"] = windowTitle;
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
                b["skippable"] = s.skippable;
                nlohmann::json screens = nlohmann::json::array();
                for (const BootPreScreen& screen : s.preScreens) screens.push_back(ProjectSettingsJson::WritePreScreen(screen));
                b["preScreens"] = screens;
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

            std::error_code ec;
            if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
            std::ofstream file(path);
            if (!file.is_open()) return false;
            file << root.dump(4);
            return true;
        }
    };

} // namespace EGGEngine
