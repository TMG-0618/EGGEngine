#pragma once
// ============================================================
// PackageWindow : メニューバーの「File」→「パッケージ化...」(ゲームを配れる形で書き出す)
//
//   書き出すもの (出力先のフォルダの中の「1_Game」フォルダに、全部まとめる)
//     1_Game/<exe の名前>.exe      : Release ビルドの exe (x64/Release/。名前だけ変えてコピー)
//     1_Game/*.dll                 : exe の隣にある DLL (dxcompiler.dll / dxil.dll など。シェーダーを読むのに要る)
//     1_Game/resources/            : 画像・モデル・音・シーン・シェーダーなど (使っていない物を除くこともできる)
//     1_Game/Library/ScriptAssemblies/ : C# スクリプト (ある場合。動かすには、遊ぶ PC に .NET 8 以降が要る)
//   書き出した resources/ProjectSettings.json だけ、最初に開くシーン (Start Scene) をこのウィンドウの指定にする
//   (プロジェクトの Project Settings は変えない)
//
//   スクリーンショット (2_Screenshot) : このウィンドウに画像 (.png / .jpg / .jpeg) をドラッグ＆ドロップして足す。
//     名前は「ゲームタイトル_タイトル」「ゲームタイトル_プレイ01」… (1 枚目がタイトル画面)。1 枚ずつ名前を変えられる。
//     1 枚も無ければ 2_Screenshot は作らない
//   zip : 1_Game と 2_Screenshot を、出力先に <zip の名前>.zip としてまとめる (日本語のファイル名もそのまま)
//
//   ・エディタ (Debug) からでも、Release の exe をビルドしてから書き出せる (Visual Studio の MSBuild を裏で呼ぶ。
//     見つからないときは、Visual Studio で Release をビルドしてから「ビルドしないで書き出す」)
//   ・ビルド・書き出しは裏で行う (エディタは止まらない)。進み具合とログはウィンドウに出る
//   ・使っていないリソースを除く (+α) : exe と、書き出すファイル (シーンの json・mtl など) の中に
//     ファイル名 / フォルダ名が出てくるかで判断する (コードで名前を組み立てて読むファイルは、名前の一部が
//     出てくれば「使う」にする)。確実ではないので、一覧で確かめて、要る物は「含める」にできる
//   ・このウィンドウの設定は UserSettings/PackageSettings.json (人それぞれ。git に上げない)
// ============================================================
#ifdef EGG_EDITOR

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <ShObjIdl.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "externals/imgui/imgui.h"
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/Editor/EditorPreferences.h"
#include "EGGEngine/Editor/FileLauncher.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/WindowApp/WindowApp.h"

namespace EGGEngine {

    class PackageWindow {
    public:
        static PackageWindow* GetInstance() {
            static PackageWindow instance;
            return &instance;
        }
        ~PackageWindow() { if (worker_.joinable()) worker_.join(); }

        // ImGui::BeginMainMenuBar() の中で呼ぶ (一番左の「File」メニュー)
        void DrawMenu() {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("パッケージ化...")) Open();
                const std::filesystem::path last = LastOutput();
                ImGui::BeginDisabled(last.empty());
                if (ImGui::MenuItem("書き出したフォルダを開く")) FileLauncher::OpenWithDefaultApp(last);
                ImGui::EndDisabled();
                ImGui::EndMenu();
            }
        }

        // ImGui::EndMainMenuBar() の後で毎フレーム呼ぶ
        void Draw() {
            if (!open_) return;
            ImGui::SetNextWindowSize(ImVec2(640.0f, 720.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("Package (パッケージ化)", &open_)) { ImGui::End(); visible_ = false; return; }
            // ドラッグ＆ドロップの受け取り用に、ウィンドウの場所を覚えておく (エクスプローラーから落とされた位置と比べる)
            visible_ = true;
            windowMin_ = ImGui::GetWindowPos();
            windowMax_ = ImVec2(windowMin_.x + ImGui::GetWindowSize().x, windowMin_.y + ImGui::GetWindowSize().y);
            if (std::vector<std::string> dropped; TakeDropped(dropped)) {
                for (const std::string& file : dropped) AddScreenshot(file);
                SaveSettings();
            }
            const bool busy = running_.load();
            bool changed = false;

            ImGui::TextDisabled("Release の exe と、起動に必要なリソース・DLL を、出力先の「%s」フォルダに書き出します", kFolderName);

            ImGui::BeginDisabled(busy);
            // ---- 出力先 ----
            ImGui::SeparatorText("出力先");
            changed |= InputString("フォルダ", settings_.outputDir);
            ImGui::SameLine();
            // フォルダを選ぶダイアログ : 別のスレッドで開き、エディタは止めない (選んだら次のフレームで受け取る)
            ImGui::BeginDisabled(picking_.load());
            if (ImGui::Button(picking_.load() ? "選んでいます..." : "選ぶ...")) StartPickFolder();
            ImGui::EndDisabled();
            if (std::string picked; TakePickedFolder(picked)) { settings_.outputDir = picked; changed = true; }
            ImGui::TextDisabled("→ %s", Utf8(OutputFolder()).c_str());

            // ---- exe ----
            ImGui::SeparatorText("exe");
            changed |= InputString("exe の名前", settings_.exeName);
            ImGui::SetItemTooltip("「チームNo_ゲームタイトル」の形 (.exe は付けなくてよい)。空ならウィンドウのタイトル");
            ImGui::TextDisabled("ウィンドウのタイトル (main.cpp の EGGEngine::Initialize で指定) : %s", WindowTitle().c_str());
            changed |= ImGui::Checkbox("Release をビルドしてから書き出す", &settings_.buildRelease);
            ImGui::SetItemTooltip("Visual Studio の MSBuild で、Release|x64 をビルドします (初めては数分かかります)");
            {
                const std::filesystem::path exe = ReleaseExePath();
                std::error_code ec;
                if (std::filesystem::exists(exe, ec)) {
                    const auto time = std::filesystem::last_write_time(exe, ec);
                    const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(time);
                    const std::time_t t = std::chrono::system_clock::to_time_t(sys);
                    std::tm tm{};
                    localtime_s(&tm, &t);
                    char when[64];
                    std::strftime(when, sizeof(when), "%Y/%m/%d %H:%M", &tm);
                    ImGui::TextDisabled("今の Release の exe : %s (%s)", Utf8(exe).c_str(), when);
                } else {
                    ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Release の exe がまだありません (%s)", Utf8(exe).c_str());
                }
            }

            // ---- 最初に開くシーン ----
            ImGui::SeparatorText("最初に開くシーン (Start Scene)");
            changed |= DrawSceneCombo();
            ImGui::TextDisabled("書き出したゲームの resources/ProjectSettings.json にだけ書きます (Project Settings は変えません)");

            // ---- 中身 ----
            ImGui::SeparatorText("中身");
            changed |= ImGui::Checkbox("書き出す前に 1_Game の中を空にする", &settings_.cleanFolder);
            changed |= ImGui::Checkbox("C# スクリプトを含める (Library/ScriptAssemblies)", &settings_.includeScripts);
            ImGui::SetItemTooltip("C# のコンポーネントを使っているなら必要。遊ぶ PC に .NET 8 以降が無いと C# の部分だけ動きません");
            changed |= ImGui::Checkbox("使っていないリソースを除く (+α)", &settings_.excludeUnused);
            ImGui::SetItemTooltip("exe と、書き出すファイルの中に名前が出てくるかで判断します。下の「調べる」で確かめられます");
            ImGui::EndDisabled();

            // ---- リソースの仕分け ----
            if (ImGui::CollapsingHeader("リソースの仕分け (使う / 使っていない)")) {
                ImGui::BeginDisabled(busy);
                if (ImGui::Button("調べる")) StartAnalyze();
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::TextDisabled("今の Release の exe と resources から調べます");
                ImGui::BeginDisabled(busy);
                std::lock_guard<std::mutex> lock(mutex_);
                if (!analysis_.empty()) {
                    uint64_t usedSize = 0, unusedSize = 0;
                    int used = 0, unused = 0;
                    for (const auto& e : analysis_) {
                        if (e.needed || IsForced(e.path)) { ++used; usedSize += e.size; } else { ++unused; unusedSize += e.size; }
                    }
                    ImGui::Text("使う : %d ファイル (%.1f MB)   使っていない : %d ファイル (%.1f MB)", used, static_cast<double>(usedSize) / 1048576.0,
                        unused, static_cast<double>(unusedSize) / 1048576.0);
                    ImGui::TextDisabled("使っていない物でも、チェックを入れると書き出します (コードで名前を組み立てて読む物など)");
                    ImGui::InputTextWithHint("##filter", "絞り込み", filter_, sizeof(filter_));
                    if (ImGui::BeginChild("Unused", ImVec2(0.0f, 220.0f), ImGuiChildFlags_Borders)) {
                        const std::string filter = Lower(filter_);
                        for (const auto& e : analysis_) {
                            if (e.needed) continue;
                            if (!filter.empty() && Lower(e.path).find(filter) == std::string::npos) continue;
                            bool forced = IsForced(e.path);
                            char label[600];
                            std::snprintf(label, sizeof(label), "%s  (%.0f KB)###%s", e.path.c_str(), static_cast<double>(e.size) / 1024.0, e.path.c_str());
                            if (ImGui::Checkbox(label, &forced)) {
                                if (forced) settings_.forceInclude.push_back(e.path);
                                else std::erase(settings_.forceInclude, e.path);
                                changed = true;
                            }
                        }
                    }
                    ImGui::EndChild();
                }
                ImGui::EndDisabled();
            }

            // ---- スクリーンショット・zip ----
            ImGui::BeginDisabled(busy);
            changed |= DrawScreenshots();
            ImGui::EndDisabled();

            // ---- 書き出す ----
            ImGui::Separator();
            ImGui::BeginDisabled(busy);
            if (ImGui::Button(settings_.buildRelease ? "ビルドして書き出す" : "書き出す", ImVec2(200.0f, 0.0f))) StartExport();
            ImGui::EndDisabled();
            if (busy) {
                ImGui::SameLine();
                ImGui::TextUnformatted(Status().c_str());
            } else if (const std::filesystem::path last = LastOutput(); !last.empty()) {
                ImGui::SameLine();
                if (ImGui::Button("書き出したフォルダを開く")) FileLauncher::OpenWithDefaultApp(last);
            }
            if (finished_ && !busy) {
                if (succeeded_) ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%s", Status().c_str());
                else ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "%s", Status().c_str());
            }
            ImGui::TextDisabled("ほかの PC (Visual Studio の無い PC) でも動くか確かめてください");

            // ---- ログ ----
            if (ImGui::BeginChild("Log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
                std::lock_guard<std::mutex> lock(mutex_);
                for (const std::string& line : log_) ImGui::TextUnformatted(line.c_str());
                if (logChanged_) { ImGui::SetScrollHereY(1.0f); logChanged_ = false; }
            }
            ImGui::EndChild();

            if (changed) SaveSettings();
            ImGui::End();
        }

        // エクスプローラーからファイルが落とされたとき (Editor の WindowApp のコールバックから)。
        // 落とされた位置 (ウィンドウの中の座標) がこのウィンドウの上なら受け取って true (画像はスクショに足す)
        bool HandleDrop(const std::vector<std::filesystem::path>& files, float x, float y) {
            if (!open_ || !visible_) return false;
            if (x < windowMin_.x || y < windowMin_.y || x > windowMax_.x || y > windowMax_.y) return false;
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& file : files) dropped_.push_back(Utf8(file));
            return true;
        }

    private:
        static constexpr const char* kFolderName = "1_Game";
        static constexpr const char* kScreenshotFolderName = "2_Screenshot";
        static constexpr const char* kSettingsFile = "PackageSettings.json";

        struct Settings {
            std::string outputDir;
            std::string exeName;
            std::string startScene;
            std::string startScenePath;
            bool buildRelease = true;
            bool cleanFolder = true;
            bool includeScripts = true;
            bool excludeUnused = false;
            std::vector<std::string> forceInclude;  // 使っていないと判断されても書き出すファイル (resources/... の形)
            // スクリーンショット・zip
            struct Screenshot {
                std::string source;                 // 元の画像 (フルパス)
                std::string name;                   // 書き出す名前 (拡張子なし)
            };
            std::vector<Screenshot> screenshots;
            std::string gameTitle;                  // スクショの名前の「ゲームタイトル」
            bool makeZip = true;
            std::string zipName;                    // zip の名前 (.zip なし)
        };
        struct Entry {
            std::string path;       // resources/... (区切りは /)
            uint64_t size = 0;
            bool needed = false;
        };

        PackageWindow() { LoadSettings(); }

        void Open() {
            open_ = true;
            if (settings_.startScene.empty() && settings_.startScenePath.empty()) {
                // 初めて開いたとき : Project Settings の Start Scene
                settings_.startScene = ProjectSettings::Get().startScene;
                settings_.startScenePath = ProjectSettings::Get().startScenePath;
            }
            if (settings_.exeName.empty()) settings_.exeName = WindowTitle();
            if (settings_.zipName.empty()) settings_.zipName = settings_.exeName;
            if (settings_.gameTitle.empty()) {
                // 「チームNo_ゲームタイトル」の「ゲームタイトル」
                const size_t at = settings_.exeName.find('_');
                settings_.gameTitle = at == std::string::npos ? settings_.exeName : settings_.exeName.substr(at + 1);
            }
        }

        // ---------------- 文字・パス ----------------
        static std::string Utf8(const std::filesystem::path& path) {
            const std::u8string s = path.u8string();
            return std::string(s.begin(), s.end());
        }
        static std::filesystem::path FromUtf8(const std::string& s) {
            return std::filesystem::path(std::u8string(s.begin(), s.end()));
        }
        static std::string WideToUtf8(const std::wstring& w) {
            if (w.empty()) return std::string();
            const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<size_t>(n), '\0');
            WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
            return s;
        }
        // ビルドのログ (外のプログラムの出力) を UTF-8 にする
        //   MSBuild / コンパイラは UTF-8 で出すことも、Windows の文字コード (日本語なら Shift-JIS) で出すこともあるので、
        //   UTF-8 として正しく読めればそのまま、読めなければ Windows の文字コードとして読む
        //   (以前は Windows の文字コードだけで読んでいたので、UTF-8 の日本語が「繧ｳ繝ｼ…」のように化けていた)
        static std::string AnsiToUtf8(const std::string& a) {
            if (a.empty()) return std::string();
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, a.c_str(), static_cast<int>(a.size()), nullptr, 0) > 0) return a;
            for (UINT codePage : { GetOEMCP(), GetACP() }) {
                const int n = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, a.c_str(), static_cast<int>(a.size()), nullptr, 0);
                if (n <= 0) continue;
                std::wstring w(static_cast<size_t>(n), L'\0');
                MultiByteToWideChar(codePage, 0, a.c_str(), static_cast<int>(a.size()), w.data(), n);
                return WideToUtf8(w);
            }
            // どちらでも読めない : 読めない文字を ? にして返す
            std::string s = a;
            for (char& c : s) if (static_cast<unsigned char>(c) >= 0x80) c = '?';
            return s;
        }
        static std::string Lower(std::string s) {
            for (char& c : s) if (static_cast<unsigned char>(c) < 0x80) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }
        static bool InputString(const char* label, std::string& value) {
            char buffer[520];
            std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
            if (!ImGui::InputText(label, buffer, sizeof(buffer))) return false;
            value = buffer;
            return true;
        }
        static std::string WindowTitle() {
            wchar_t title[256] = {};
            if (HWND hwnd = WindowApp::GetInstance()->GetHwnd()) GetWindowTextW(hwnd, title, 256);
            return WideToUtf8(title);
        }
        // exe の名前 (Windows のファイル名に使えない文字は _ にする)
        std::string ExeFileName() const {
            std::string name = settings_.exeName.empty() ? WindowTitle() : settings_.exeName;
            if (name.size() > 4 && Lower(name.substr(name.size() - 4)) == ".exe") name.resize(name.size() - 4);
            for (char& c : name) if (std::string("\\/:*?\"<>|").find(c) != std::string::npos) c = '_';
            if (name.empty()) name = "Game";
            return name + ".exe";
        }
        // プロジェクトのフォルダ (今の作業フォルダ。resources と .sln がある所)
        static std::filesystem::path ProjectDir() {
            std::error_code ec;
            return std::filesystem::current_path(ec);
        }
        static std::filesystem::path SolutionPath() {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(ProjectDir(), ec)) {
                if (e.is_regular_file(ec) && Lower(Utf8(e.path().extension())) == ".sln") return e.path();
            }
            return {};
        }
        // Release の exe (今の exe と同じ名前)。出力先はプロジェクトの設定で違うので、次の順に探して最初に見つかった所 :
        //   1. 今の exe のフォルダの隣の Release   (例 : generated/outputs/Debug/ → generated/outputs/Release/。EGGEngineDev の形)
        //   2. <ソリューションのフォルダ>/x64/Release
        //   3. <ソリューションのフォルダ>/../generated/outputs/Release
        //   どれも無ければ (まだビルドしていない) 1 の場所
        static std::filesystem::path ReleaseExePath() {
            wchar_t self[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, self, MAX_PATH);
            const std::filesystem::path selfPath(self);
            const std::filesystem::path exeName = selfPath.filename();
            std::filesystem::path sln = SolutionPath();
            const std::filesystem::path dir = sln.empty() ? ProjectDir() : sln.parent_path();
            const std::filesystem::path candidates[] = {
                selfPath.parent_path().parent_path() / "Release" / exeName,
                dir / "x64" / "Release" / exeName,
                dir / ".." / "generated" / "outputs" / "Release" / exeName,
            };
            std::error_code ec;
            for (const auto& c : candidates) {
                if (std::filesystem::is_regular_file(c, ec)) return std::filesystem::weakly_canonical(c, ec);
            }
            return candidates[0];
        }
        // 出力先 (この中に 1_Game / 2_Screenshot / <zip>.zip を作る)
        std::filesystem::path BaseFolder() const {
            return settings_.outputDir.empty() ? ProjectDir() / "Package" : FromUtf8(settings_.outputDir);
        }
        std::filesystem::path OutputFolder() const { return BaseFolder() / kFolderName; }
        std::filesystem::path ScreenshotFolder() const { return BaseFolder() / kScreenshotFolderName; }
        static std::string SafeFileName(std::string name) {
            for (char& c : name) if (std::string("\\/:*?\"<>|").find(c) != std::string::npos) c = '_';
            return name;
        }
        std::string ZipFileName() const {
            std::string name = settings_.zipName.empty() ? ExeFileName().substr(0, ExeFileName().size() - 4) : settings_.zipName;
            if (name.size() > 4 && Lower(name.substr(name.size() - 4)) == ".zip") name.resize(name.size() - 4);
            name = SafeFileName(name);
            return (name.empty() ? std::string("Game") : name) + ".zip";
        }
        // index 番目のスクショの決まった名前 (0 = タイトル、1 から = プレイ 01, 02 …)
        std::string DefaultScreenshotName(size_t index) const {
            if (index == 0) return settings_.gameTitle + "_タイトル";
            char number[16];
            std::snprintf(number, sizeof(number), "%02d", static_cast<int>(index));
            return settings_.gameTitle + "_プレイ" + number;
        }
        static std::string ScreenshotExtension(const std::string& source) {
            std::string ext = Lower(Utf8(FromUtf8(source).extension()));
            return ext.empty() ? std::string(".png") : ext;
        }

        // ---------------- 設定の保存 ----------------
        void LoadSettings() {
            std::ifstream file(FromUtf8(EditorPreferences::Path(kSettingsFile)));
            if (!file.is_open()) return;
            const nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
            if (!j.is_object()) return;
            auto str = [&j](const char* key, std::string& out) { if (j.contains(key) && j[key].is_string()) out = j[key].get<std::string>(); };
            auto boolean = [&j](const char* key, bool& out) { if (j.contains(key) && j[key].is_boolean()) out = j[key].get<bool>(); };
            str("outputDir", settings_.outputDir);
            str("exeName", settings_.exeName);
            str("startScene", settings_.startScene);
            str("startScenePath", settings_.startScenePath);
            boolean("buildRelease", settings_.buildRelease);
            boolean("cleanFolder", settings_.cleanFolder);
            boolean("includeScripts", settings_.includeScripts);
            boolean("excludeUnused", settings_.excludeUnused);
            str("gameTitle", settings_.gameTitle);
            str("zipName", settings_.zipName);
            boolean("makeZip", settings_.makeZip);
            if (j.contains("screenshots") && j["screenshots"].is_array()) {
                for (const auto& s : j["screenshots"]) {
                    if (!s.is_object()) continue;
                    Settings::Screenshot shot;
                    if (s.contains("source") && s["source"].is_string()) shot.source = s["source"].get<std::string>();
                    if (s.contains("name") && s["name"].is_string()) shot.name = s["name"].get<std::string>();
                    if (!shot.source.empty()) settings_.screenshots.push_back(shot);
                }
            }
            if (j.contains("forceInclude") && j["forceInclude"].is_array()) {
                for (const auto& p : j["forceInclude"]) if (p.is_string()) settings_.forceInclude.push_back(p.get<std::string>());
            }
        }
        void SaveSettings() const {
            nlohmann::json j;
            j["outputDir"] = settings_.outputDir;
            j["exeName"] = settings_.exeName;
            j["startScene"] = settings_.startScene;
            j["startScenePath"] = settings_.startScenePath;
            j["buildRelease"] = settings_.buildRelease;
            j["cleanFolder"] = settings_.cleanFolder;
            j["includeScripts"] = settings_.includeScripts;
            j["excludeUnused"] = settings_.excludeUnused;
            j["forceInclude"] = settings_.forceInclude;
            j["gameTitle"] = settings_.gameTitle;
            j["zipName"] = settings_.zipName;
            j["makeZip"] = settings_.makeZip;
            nlohmann::json shots = nlohmann::json::array();
            for (const auto& s : settings_.screenshots) shots.push_back({ { "source", s.source }, { "name", s.name } });
            j["screenshots"] = shots;
            EditorPreferences::EnsureDirectory();
            std::ofstream file(FromUtf8(EditorPreferences::Path(kSettingsFile)));
            if (file.is_open()) file << j.dump(4);
        }
        bool IsForced(const std::string& path) const {
            return std::find(settings_.forceInclude.begin(), settings_.forceInclude.end(), path) != settings_.forceInclude.end();
        }

        // ---------------- シーンの選択 ----------------
        bool DrawSceneCombo() {
            bool changed = false;
            const std::string preview = settings_.startScene.empty() ? std::string("(未設定 : main.cpp の指定)") : settings_.startScene;
            if (ImGui::BeginCombo("シーン", preview.c_str())) {
                if (ImGui::Selectable("(未設定 : main.cpp の指定)", settings_.startScene.empty())) {
                    settings_.startScene.clear(); settings_.startScenePath.clear(); changed = true;
                }
                ImGui::Separator();
                for (const std::string& name : SceneManager::GetCodeSceneNames()) {
                    if (ImGui::Selectable(name.c_str(), settings_.startScenePath.empty() && settings_.startScene == name)) {
                        settings_.startScene = name; settings_.startScenePath.clear(); changed = true;
                    }
                }
                const auto dataScenes = SceneManager::GetDataScenes();
                if (!dataScenes.empty()) ImGui::Separator();
                for (const auto& scene : dataScenes) {
                    ImGui::PushID(scene.path.c_str());
                    if (ImGui::Selectable(scene.name.c_str(), settings_.startScenePath == scene.path)) {
                        settings_.startScene = scene.name; settings_.startScenePath = scene.path; changed = true;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Project Settings と同じにする")) {
                settings_.startScene = ProjectSettings::Get().startScene;
                settings_.startScenePath = ProjectSettings::Get().startScenePath;
                changed = true;
            }
            return changed;
        }

        // フォルダを選ぶダイアログ (COM を使うので別のスレッドで開く)
        //   ※閉じるまで待たない。以前は、エディタのウィンドウを親にして開き、閉じるまでメインのスレッドで待っていたため、
        //     ダイアログが親 (メインのスレッド) に送るメッセージに誰も答えられず、お互いに待ち続けて固まっていた (デッドロック)。
        //     今は親を付けずに開いて待たず、選んだ結果は次のフレームで TakePickedFolder が受け取る
        void StartPickFolder() {
            if (picking_.exchange(true)) return;
            std::thread([this] {
                std::wstring picked;
                if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
                    IFileOpenDialog* dialog = nullptr;
                    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
                        DWORD options = 0;
                        dialog->GetOptions(&options);
                        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
                        dialog->SetTitle(L"書き出す場所 (この中に 1_Game フォルダを作ります)");
                        if (SUCCEEDED(dialog->Show(nullptr))) {
                            IShellItem* item = nullptr;
                            if (SUCCEEDED(dialog->GetResult(&item))) {
                                PWSTR path = nullptr;
                                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) { picked = path; CoTaskMemFree(path); }
                                item->Release();
                            }
                        }
                        dialog->Release();
                    }
                    CoUninitialize();
                }
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    pickedFolder_ = WideToUtf8(picked);
                    pickedReady_ = !picked.empty();
                }
                picking_ = false;
            }).detach();    // エディタを閉じるときにダイアログが開いていても待たない
        }
        bool TakePickedFolder(std::string& out) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!pickedReady_) return false;
            pickedReady_ = false;
            out = pickedFolder_;
            return true;
        }


        // ---------------- ログ・状態 ----------------
        void Log(const std::string& line) {
            std::lock_guard<std::mutex> lock(mutex_);
            log_.push_back(line);
            if (log_.size() > 2000) log_.erase(log_.begin(), log_.begin() + 500);
            logChanged_ = true;
        }
        void SetStatus(const std::string& status) {
            std::lock_guard<std::mutex> lock(mutex_);
            status_ = status;
        }
        std::string Status() {
            std::lock_guard<std::mutex> lock(mutex_);
            return status_;
        }
        std::filesystem::path LastOutput() {
            std::lock_guard<std::mutex> lock(mutex_);
            return lastOutput_;
        }

        // コマンドを実行して、出力を 1 行ずつログに出す。終了コードを返す (起動できなければ -1)
        int Run(const std::wstring& commandLine, const std::filesystem::path& workingDir, std::vector<std::string>* outLines = nullptr) {
            SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
            HANDLE readPipe = nullptr, writePipe = nullptr;
            if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return -1;
            SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = writePipe;
            si.hStdError = writePipe;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
            PROCESS_INFORMATION pi{};
            std::wstring command = commandLine;
            const std::wstring dir = workingDir.wstring();
            const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                dir.empty() ? nullptr : dir.c_str(), &si, &pi);
            CloseHandle(writePipe);
            if (!ok) { CloseHandle(readPipe); return -1; }
            std::string pending;
            char buffer[4096];
            DWORD read = 0;
            while (ReadFile(readPipe, buffer, static_cast<DWORD>(sizeof(buffer)), &read, nullptr) && read > 0) {
                pending.append(buffer, read);
                size_t at;
                while ((at = pending.find('\n')) != std::string::npos) {
                    std::string line = pending.substr(0, at);
                    pending.erase(0, at + 1);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    line = AnsiToUtf8(line);
                    if (outLines) outLines->push_back(line);
                    else Log(line);
                }
            }
            if (!pending.empty()) { if (outLines) outLines->push_back(AnsiToUtf8(pending)); else Log(AnsiToUtf8(pending)); }
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD code = 0;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            CloseHandle(readPipe);
            return static_cast<int>(code);
        }

        // MSBuild.exe を探す (Visual Studio Installer の vswhere で)
        std::filesystem::path FindMSBuild() {
            wchar_t programFiles[MAX_PATH] = {};
            if (!GetEnvironmentVariableW(L"ProgramFiles(x86)", programFiles, MAX_PATH)) return {};
            const std::filesystem::path vswhere = std::filesystem::path(programFiles) / L"Microsoft Visual Studio" / L"Installer" / L"vswhere.exe";
            std::error_code ec;
            if (!std::filesystem::exists(vswhere, ec)) return {};
            std::vector<std::string> lines;
            Run(L"\"" + vswhere.wstring() + L"\" -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find MSBuild\\**\\Bin\\MSBuild.exe",
                {}, &lines);
            for (const std::string& line : lines) {
                const std::filesystem::path path = FromUtf8(line);
                if (!line.empty() && std::filesystem::exists(path, ec)) return path;
            }
            return {};
        }

        bool BuildRelease() {
            SetStatus("Release をビルドしています...");
            const std::filesystem::path sln = SolutionPath();
            if (sln.empty()) { Log("[エラー] .sln が見つかりません (" + Utf8(ProjectDir()) + ")"); return false; }
            const std::filesystem::path msbuild = FindMSBuild();
            if (msbuild.empty()) {
                Log("[エラー] MSBuild が見つかりません。Visual Studio で Release|x64 をビルドしてから、「Release をビルドしてから書き出す」を外して書き出してください");
                return false;
            }
            Log("MSBuild : " + Utf8(msbuild));
            SetEnvironmentVariableW(L"VSLANG", L"1033");     // ログを英語にする (文字化けしないように)
            const std::wstring command = L"\"" + msbuild.wstring() + L"\" \"" + sln.wstring() +
                L"\" /t:Build /p:Configuration=Release /p:Platform=x64 /m /nologo /v:minimal";
            const int code = Run(command, sln.parent_path());
            if (code != 0) { Log("[エラー] ビルドに失敗しました (終了コード " + std::to_string(code) + ")"); return false; }
            Log("ビルドできました");
            return true;
        }

        // ---------------- リソースの仕分け ----------------
        // ファイルの中の「文字の並び」を取り出して、名前の候補 (小文字) にする
        static void CollectTokens(const std::vector<char>& data, std::unordered_set<std::string>& tokens) {
            auto isNameChar = [](unsigned char c) {
                return c >= 0x80 || std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/' || c == '\\' || c == ' ';
            };
            std::string current;
            auto flush = [&]() {
                // 前後の空白・区切りを落とす
                size_t b = 0, e = current.size();
                while (b < e && (current[b] == ' ' || current[b] == '.' || current[b] == '/' || current[b] == '\\')) ++b;
                while (e > b && (current[e - 1] == ' ' || current[e - 1] == '/' || current[e - 1] == '\\')) --e;
                if (e - b >= 3) {
                    std::string token = Lower(current.substr(b, e - b));
                    std::replace(token.begin(), token.end(), '\\', '/');
                    tokens.insert(token);
                    // パスの一部 (フォルダ名・ファイル名) も
                    size_t start = 0;
                    for (size_t i = 0; i <= token.size(); ++i) {
                        if (i == token.size() || token[i] == '/') {
                            if (i - start >= 3) tokens.insert(token.substr(start, i - start));
                            start = i + 1;
                        }
                    }
                }
                current.clear();
            };
            for (char ch : data) {
                if (isNameChar(static_cast<unsigned char>(ch))) { current.push_back(ch); if (current.size() > 512) flush(); }
                else flush();
            }
            flush();
        }
        static bool ReadFileBytes(const std::filesystem::path& path, std::vector<char>& out, size_t limit = 64u << 20) {
            std::ifstream file(path, std::ios::binary);
            if (!file.is_open()) return false;
            file.seekg(0, std::ios::end);
            const std::streamoff size = file.tellg();
            file.seekg(0);
            out.resize(static_cast<size_t>((std::min)(size, static_cast<std::streamoff>(limit))));
            file.read(out.data(), static_cast<std::streamsize>(out.size()));
            return true;
        }
        // 中の名前を調べるファイルか (テキスト・名前が入っている物)
        static bool IsScannable(const std::string& ext) {
            static const std::set<std::string> kExt = { ".json", ".mtl", ".gltf", ".fbx", ".hlsl", ".hlsli", ".txt", ".csv", ".xml", ".ini" };
            return kExt.count(ext) > 0;
        }
        // 必ず含めるファイル (シェーダー・エンジンの画像など)
        static bool IsAlwaysNeeded(const std::string& path, const std::string& ext) {
            const std::string p = Lower(path);
            static const char* kDirs[] = { "resources/shader/", "resources/engine/", "resources/transitions/", "resources/primitives/" };
            for (const char* d : kDirs) if (p.rfind(d, 0) == 0) return true;
            return ext == ".hlsl" || ext == ".hlsli" || p == "resources/projectsettings.json";
        }

        // exe と resources を調べて、resources の各ファイルが使われていそうか決める
        std::vector<Entry> Analyze(const std::filesystem::path& exe) {
            std::vector<Entry> entries;
            std::vector<std::string> lowerPaths, exts;
            std::error_code ec;
            const std::filesystem::path root = ProjectDir();
            for (auto it = std::filesystem::recursive_directory_iterator(root / "resources", ec);
                it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                Entry e;
                e.path = Utf8(std::filesystem::relative(it->path(), root, ec).generic_u8string());
                e.size = it->file_size(ec);
                entries.push_back(e);
                lowerPaths.push_back(Lower(e.path));
                exts.push_back(Lower(Utf8(it->path().extension())));
            }
            std::unordered_set<std::string> tokens;
            std::vector<char> data;
            if (ReadFileBytes(exe, data)) CollectTokens(data, tokens);
            else Log("[注意] exe を読めませんでした。名前の手がかりは resources の中だけになります");
            // 開くシーンの名前
            tokens.insert(Lower(settings_.startScene));
            if (!settings_.startScenePath.empty()) tokens.insert(Lower(settings_.startScenePath));

            auto matches = [&](size_t i) {
                const std::string& p = lowerPaths[i];
                const size_t slash = p.find_last_of('/');
                const std::string name = slash == std::string::npos ? p : p.substr(slash + 1);
                const size_t dot = name.find('.');
                const std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
                if (tokens.count(p) || tokens.count(name)) return true;
                if (stem.size() >= 3 && tokens.count(stem)) return true;
                // フォルダごと指定されている (例 : "resources/engine/intro/" + 名前 で読む)
                for (size_t at = p.find('/'); at != std::string::npos; at = p.find('/', at + 1)) {
                    const std::string dir = p.substr(0, at);
                    if (dir.size() > 10 && tokens.count(dir)) return true;     // "resources/" だけでは決めない
                }
                return false;
            };
            // 使う物の中の名前で、さらに使う物が見つからなくなるまで繰り返す (シーンの json → モデル → mtl → 画像 …)
            std::vector<bool> scanned(entries.size(), false);
            for (bool grew = true; grew;) {
                grew = false;
                for (size_t i = 0; i < entries.size(); ++i) {
                    if (entries[i].needed) continue;
                    if (IsAlwaysNeeded(lowerPaths[i], exts[i]) || matches(i)) { entries[i].needed = true; grew = true; }
                }
                for (size_t i = 0; i < entries.size(); ++i) {
                    if (!entries[i].needed || scanned[i]) continue;
                    scanned[i] = true;
                    const std::filesystem::path file = root / FromUtf8(entries[i].path);
                    if (IsScannable(exts[i])) {
                        if (ReadFileBytes(file, data)) CollectTokens(data, tokens);
                    } else if (exts[i] == ".obj") {
                        // obj は mtllib の行だけ (数字ばかりで大きいので)
                        std::ifstream obj(file);
                        std::string line;
                        while (std::getline(obj, line)) {
                            if (line.rfind("mtllib", 0) == 0) { std::vector<char> l(line.begin(), line.end()); CollectTokens(l, tokens); }
                        }
                    }
                }
            }
            std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.path < b.path; });
            return entries;
        }

        void StartAnalyze() {
            if (running_.exchange(true)) return;
            if (worker_.joinable()) worker_.join();
            finished_ = false;
            worker_ = std::thread([this] {
                SetStatus("リソースを調べています...");
                const std::filesystem::path exe = ReleaseExePath();
                auto result = Analyze(exe);
                int unused = 0;
                for (const auto& e : result) if (!e.needed) ++unused;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    analysis_ = std::move(result);
                }
                Log("調べました : 使っていないかもしれないファイル " + std::to_string(unused) + " 個");
                SetStatus("");
                running_ = false;
            });
        }

        // ---------------- 書き出し ----------------
        static bool CopyOne(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error) {
            std::error_code ec;
            std::filesystem::create_directories(to.parent_path(), ec);
            std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) { error = ec.message(); return false; }
            return true;
        }

        bool Export() {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path root = ProjectDir();
            if (settings_.buildRelease && !BuildRelease()) return false;

            const fs::path exe = ReleaseExePath();
            if (!fs::exists(exe, ec)) { Log("[エラー] Release の exe がありません : " + Utf8(exe)); return false; }

            // 使っていない物を除くなら、先に調べる
            std::vector<Entry> entries;
            if (settings_.excludeUnused) {
                SetStatus("リソースを調べています...");
                entries = Analyze(exe);
                std::lock_guard<std::mutex> lock(mutex_);
                analysis_ = entries;
            }

            const fs::path out = OutputFolder();
            if (out.filename() != kFolderName) { Log("[エラー] 出力先がおかしいです"); return false; }
            SetStatus("書き出しています...");
            if (settings_.cleanFolder && fs::exists(out, ec)) {
                // 1_Game の中だけを空にする
                for (const auto& e : fs::directory_iterator(out, ec)) fs::remove_all(e.path(), ec);
                if (ec) { Log("[エラー] 1_Game の中を消せませんでした (exe を起動したままになっていませんか) : " + ec.message()); return false; }
            }
            fs::create_directories(out, ec);
            if (ec) { Log("[エラー] フォルダを作れませんでした : " + Utf8(out) + " (" + ec.message() + ")"); return false; }

            std::string error;
            // exe (名前を変えて) と DLL
            if (!CopyOne(exe, out / FromUtf8(ExeFileName()), error)) { Log("[エラー] exe をコピーできませんでした : " + error); return false; }
            Log("exe : " + ExeFileName());
            int dlls = 0;
            for (const auto& e : fs::directory_iterator(exe.parent_path(), ec)) {
                if (!e.is_regular_file(ec) || Lower(Utf8(e.path().extension())) != ".dll") continue;
                if (CopyOne(e.path(), out / e.path().filename(), error)) { Log("dll : " + Utf8(e.path().filename())); ++dlls; }
            }
            if (dlls == 0) Log("[注意] exe の隣に DLL がありません (dxcompiler.dll / dxil.dll が無いと起動できません)");

            // resources
            int copied = 0, skipped = 0;
            uint64_t bytes = 0;
            for (auto it = fs::recursive_directory_iterator(root / "resources", ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                const std::string rel = Utf8(fs::relative(it->path(), root, ec).generic_u8string());
                if (settings_.excludeUnused && !IsForced(rel)) {
                    const auto found = std::find_if(entries.begin(), entries.end(), [&rel](const Entry& e) { return e.path == rel; });
                    if (found != entries.end() && !found->needed) { ++skipped; continue; }
                }
                if (!CopyOne(it->path(), out / FromUtf8(rel), error)) { Log("[エラー] " + rel + " : " + error); return false; }
                ++copied;
                bytes += it->file_size(ec);
                if (copied % 50 == 0) SetStatus("書き出しています... (" + std::to_string(copied) + " ファイル)");
            }
            char line[160];
            std::snprintf(line, sizeof(line), "resources : %d ファイル (%.1f MB)%s", copied, static_cast<double>(bytes) / 1048576.0,
                settings_.excludeUnused ? (" / 除いた : " + std::to_string(skipped) + " ファイル").c_str() : "");
            Log(line);

            // 最初に開くシーン : 書き出した ProjectSettings.json だけ変える
            ProjectSettings packaged = ProjectSettings::Get();
            packaged.startScene = settings_.startScene;
            packaged.startScenePath = settings_.startScenePath;
            if (!packaged.SaveTo(out / "resources" / "ProjectSettings.json")) { Log("[エラー] ProjectSettings.json を書けませんでした"); return false; }
            Log("Start Scene : " + (settings_.startScene.empty() ? std::string("(main.cpp の指定)") : settings_.startScene));

            // C# スクリプト
            const fs::path scripts = root / "Library" / "ScriptAssemblies";
            if (settings_.includeScripts && fs::exists(scripts, ec)) {
                int count = 0;
                for (auto it = fs::recursive_directory_iterator(scripts, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (ec) break;
                    if (!it->is_regular_file(ec)) continue;
                    const fs::path rel = fs::relative(it->path(), root, ec);
                    if (CopyOne(it->path(), out / rel, error)) ++count;
                }
                Log("C# スクリプト : " + std::to_string(count) + " ファイル");
            }

            // スクリーンショット (1 枚も無ければ 2_Screenshot は作らない)
            const fs::path shots = ScreenshotFolder();
            if (settings_.cleanFolder || settings_.screenshots.empty()) fs::remove_all(shots, ec);
            if (!settings_.screenshots.empty()) {
                fs::create_directories(shots, ec);
                int count = 0;
                for (const auto& shot : settings_.screenshots) {
                    const std::string name = SafeFileName(shot.name.empty() ? std::string("screenshot") : shot.name) + ScreenshotExtension(shot.source);
                    if (!CopyOne(FromUtf8(shot.source), shots / FromUtf8(name), error)) {
                        Log("[エラー] スクショをコピーできませんでした : " + shot.source + " (" + error + ")");
                        return false;
                    }
                    Log("スクショ : " + name);
                    ++count;
                }
                if (count < 4) Log("[注意] スクショは 4 枚以上必要です (今 " + std::to_string(count) + " 枚)");
            }

            // zip にまとめる (1_Game と 2_Screenshot)
            if (settings_.makeZip) {
                SetStatus("zip にまとめています...");
                std::vector<fs::path> folders = { out };
                if (!settings_.screenshots.empty()) folders.push_back(shots);
                if (!WriteZip(BaseFolder() / FromUtf8(ZipFileName()), folders)) return false;
            }
            {
                std::lock_guard<std::mutex> lock(mutex_);
                lastOutput_ = BaseFolder();
            }
            Log("書き出しました : " + Utf8(out));
            return true;
        }

        void StartExport() {
            if (running_.exchange(true)) return;
            if (worker_.joinable()) worker_.join();
            SaveSettings();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                log_.clear();
            }
            finished_ = false;
            worker_ = std::thread([this] {
                const bool ok = Export();
                succeeded_ = ok;
                SetStatus(ok ? "書き出しました : " + Utf8(OutputFolder()) : "失敗しました (ログを見てください)");
                finished_ = true;
                running_ = false;
            });
        }

        Settings settings_;
        bool open_ = false;
        std::thread worker_;
        std::atomic<bool> running_{ false };
        std::atomic<bool> finished_{ false };
        std::atomic<bool> succeeded_{ false };
        std::mutex mutex_;
        std::vector<std::string> log_;
        bool logChanged_ = false;
        std::string status_;
        std::vector<Entry> analysis_;
        std::filesystem::path lastOutput_;
        char filter_[128] = {};
        bool visible_ = false;
        ImVec2 windowMin_{}, windowMax_{};
        std::vector<std::string> dropped_;      // 落とされたファイル (次の Draw で受け取る)

        bool TakeDropped(std::vector<std::string>& out) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (dropped_.empty()) return false;
            out.swap(dropped_);
            return true;
        }
        void AddScreenshot(const std::string& file) {
            const std::string ext = ScreenshotExtension(file);
            if (ext != ".png" && ext != ".jpg" && ext != ".jpeg") {
                Log("[注意] スクショにできるのは .png / .jpg / .jpeg だけです : " + file);
                return;
            }
            for (const auto& s : settings_.screenshots) if (s.source == file) return;     // 同じ画像は 1 回だけ
            Settings::Screenshot shot;
            shot.source = file;
            shot.name = DefaultScreenshotName(settings_.screenshots.size());
            settings_.screenshots.push_back(shot);
        }

        // スクリーンショット (2_Screenshot) と zip の欄
        bool DrawScreenshots() {
            bool changed = false;
            ImGui::SeparatorText("スクリーンショット (2_Screenshot)");
            ImGui::TextDisabled("画像 (.png / .jpg) を、エクスプローラーからこのウィンドウにドラッグ＆ドロップして足します");
            changed |= InputString("ゲームタイトル", settings_.gameTitle);
            ImGui::SetItemTooltip("スクショの名前の「ゲームタイトル_タイトル」「ゲームタイトル_プレイ01」の部分");
            ImGui::SameLine();
            if (ImGui::SmallButton("名前を振り直す")) {
                for (size_t i = 0; i < settings_.screenshots.size(); ++i) settings_.screenshots[i].name = DefaultScreenshotName(i);
                changed = true;
            }
            ImGui::SetItemTooltip("1 枚目 = ゲームタイトル_タイトル、2 枚目から = ゲームタイトル_プレイ01, 02 …");
            int remove = -1, moveFrom = -1, moveTo = -1;
            std::set<std::string> names;
            bool duplicate = false;
            for (size_t i = 0; i < settings_.screenshots.size(); ++i) {
                auto& shot = settings_.screenshots[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::Text("%d.", static_cast<int>(i) + 1);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(260.0f);
                changed |= InputString("##name", shot.name);
                ImGui::SameLine();
                ImGui::TextDisabled("%s", ScreenshotExtension(shot.source).c_str());
                ImGui::SameLine();
                ImGui::BeginDisabled(i == 0);
                if (ImGui::ArrowButton("##up", ImGuiDir_Up)) { moveFrom = static_cast<int>(i); moveTo = moveFrom - 1; }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(i + 1 >= settings_.screenshots.size());
                if (ImGui::ArrowButton("##down", ImGuiDir_Down)) { moveFrom = static_cast<int>(i); moveTo = moveFrom + 1; }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) remove = static_cast<int>(i);
                std::error_code ec;
                const bool exists = std::filesystem::exists(FromUtf8(shot.source), ec);
                if (exists) ImGui::TextDisabled("    %s", shot.source.c_str());
                else ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "    元の画像がありません : %s", shot.source.c_str());
                if (!names.insert(Lower(shot.name + ScreenshotExtension(shot.source))).second) duplicate = true;
                ImGui::PopID();
            }
            if (remove >= 0) { settings_.screenshots.erase(settings_.screenshots.begin() + remove); changed = true; }
            if (moveFrom >= 0) { std::swap(settings_.screenshots[moveFrom], settings_.screenshots[moveTo]); changed = true; }
            if (settings_.screenshots.empty()) {
                ImGui::TextDisabled("(まだありません。1 枚も無ければ 2_Screenshot は作りません)");
            } else if (settings_.screenshots.size() < 4) {
                ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "提出には 4 枚以上必要です (今 %d 枚。1 枚目はタイトル画面)",
                    static_cast<int>(settings_.screenshots.size()));
            }
            if (duplicate) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "同じ名前のスクショがあります (後のもので上書きされます)");

            ImGui::SeparatorText("zip");
            changed |= ImGui::Checkbox("1_Game と 2_Screenshot を zip にまとめる", &settings_.makeZip);
            ImGui::BeginDisabled(!settings_.makeZip);
            changed |= InputString("zip の名前", settings_.zipName);
            ImGui::TextDisabled("→ %s", Utf8(BaseFolder() / FromUtf8(ZipFileName())).c_str());
            ImGui::EndDisabled();
            return changed;
        }

        // ---------------- zip (圧縮なしで格納する。ファイル名は UTF-8 の印付き = 日本語の名前もそのまま) ----------------
        static uint32_t Crc32(const char* data, size_t size, uint32_t crc = 0) {
            static uint32_t table[256];
            static bool ready = false;
            if (!ready) {
                for (uint32_t i = 0; i < 256; ++i) {
                    uint32_t c = i;
                    for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                    table[i] = c;
                }
                ready = true;
            }
            crc = ~crc;
            for (size_t i = 0; i < size; ++i) crc = table[(crc ^ static_cast<uint8_t>(data[i])) & 0xFFu] ^ (crc >> 8);
            return ~crc;
        }
        // folders の中身を全部、zip の中ではそのフォルダ名から始まる場所に入れる
        bool WriteZip(const std::filesystem::path& zipPath, const std::vector<std::filesystem::path>& folders) {
            namespace fs = std::filesystem;
            std::ofstream zip(zipPath, std::ios::binary | std::ios::trunc);
            if (!zip.is_open()) { Log("[エラー] zip を作れませんでした : " + Utf8(zipPath)); return false; }
            auto put16 = [&zip](uint32_t v) { const char b[2] = { char(v & 0xFF), char((v >> 8) & 0xFF) }; zip.write(b, 2); };
            auto put32 = [&zip](uint32_t v) { const char b[4] = { char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF), char((v >> 24) & 0xFF) }; zip.write(b, 4); };
            // 時刻 (今。DOS の形)
            SYSTEMTIME now{};
            GetLocalTime(&now);
            const uint32_t dosTime = (static_cast<uint32_t>(now.wHour) << 11) | (static_cast<uint32_t>(now.wMinute) << 5) | (now.wSecond / 2u);
            const uint32_t dosDate = (static_cast<uint32_t>(now.wYear - 1980) << 9) | (static_cast<uint32_t>(now.wMonth) << 5) | now.wDay;
            struct Record { std::string name; uint32_t crc, size, offset; };
            std::vector<Record> records;
            std::vector<char> data;
            std::error_code ec;
            for (const fs::path& folder : folders) {
                if (!fs::exists(folder, ec)) continue;
                for (auto it = fs::recursive_directory_iterator(folder, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (ec) break;
                    if (!it->is_regular_file(ec)) continue;
                    if (!ReadFileBytes(it->path(), data, 0xFFFFFFFFu)) { Log("[エラー] 読めません : " + Utf8(it->path())); return false; }
                    const uint64_t offset = static_cast<uint64_t>(zip.tellp());
                    if (offset + data.size() > 0xFFFFFFFFull) { Log("[エラー] zip が大きすぎます (4GB まで)"); return false; }
                    Record r;
                    r.name = Utf8(folder.filename()) + "/" + Utf8(fs::relative(it->path(), folder, ec).generic_u8string());
                    r.crc = Crc32(data.data(), data.size());
                    r.size = static_cast<uint32_t>(data.size());
                    r.offset = static_cast<uint32_t>(offset);
                    // ローカルヘッダ
                    put32(0x04034b50u); put16(20); put16(0x0800); put16(0); put16(dosTime); put16(dosDate);
                    put32(r.crc); put32(r.size); put32(r.size); put16(static_cast<uint32_t>(r.name.size())); put16(0);
                    zip.write(r.name.data(), static_cast<std::streamsize>(r.name.size()));
                    zip.write(data.data(), static_cast<std::streamsize>(data.size()));
                    records.push_back(std::move(r));
                    if (records.size() % 50 == 0) SetStatus("zip にまとめています... (" + std::to_string(records.size()) + " ファイル)");
                }
            }
            if (records.size() > 0xFFFF) { Log("[エラー] zip に入れるファイルが多すぎます"); return false; }
            // 中央ディレクトリ
            const uint32_t centralStart = static_cast<uint32_t>(zip.tellp());
            for (const Record& r : records) {
                put32(0x02014b50u); put16(20); put16(20); put16(0x0800); put16(0); put16(dosTime); put16(dosDate);
                put32(r.crc); put32(r.size); put32(r.size); put16(static_cast<uint32_t>(r.name.size())); put16(0); put16(0);
                put16(0); put16(0); put32(0); put32(r.offset);
                zip.write(r.name.data(), static_cast<std::streamsize>(r.name.size()));
            }
            const uint32_t centralSize = static_cast<uint32_t>(zip.tellp()) - centralStart;
            put32(0x06054b50u); put16(0); put16(0);
            put16(static_cast<uint32_t>(records.size())); put16(static_cast<uint32_t>(records.size()));
            put32(centralSize); put32(centralStart); put16(0);
            zip.close();
            if (!zip) { Log("[エラー] zip を書き込めませんでした"); return false; }
            Log("zip : " + Utf8(zipPath.filename()) + " (" + std::to_string(records.size()) + " ファイル)");
            return true;
        }
        std::atomic<bool> picking_{ false };    // フォルダを選ぶダイアログを開いている
        std::string pickedFolder_;
        bool pickedReady_ = false;
    };

} // namespace EGGEngine

#endif
