#pragma once
// ============================================================
// PackageWindow : メニューバーの「File」→「パッケージ化...」(ゲームを配れる形で書き出す)
//
//   書き出すもの (出力先のフォルダの中の「1_Game」フォルダに、全部まとめる)
//     1_Game/<exe の名前>.exe      : Release ビルドの exe (x64/Release/。名前だけ変えてコピー)
//     1_Game/*.dll                 : exe の隣にある DLL (dxcompiler.dll / dxil.dll など。シェーダーを読むのに要る)
//     1_Game/resources/            : 画像・モデル・音・シーン・シェーダーなど (使っていない物を除くこともできる)
//     1_Game/Assets/Scripts/       : スクリプト (*.as)。起動時に exe がコンパイルする (AngelScript は exe に入っているので、他に要る物は無い)
//   書き出した ProjectSettings.json (ProjectSettings::kFilePath の場所) だけ、最初に開くシーン (Start Scene) をこのウィンドウの指定にする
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
//   ・使っていないリソースを除く (+α) : 決め方は 2 つ
//     開始シーンから辿る (おすすめ) : 開始シーン → ボタンの ChangeScene・コンポーネントのソースに書かれたシーン名 / シーンのファイル … と辿り、
//       通るシーンが使う物 (json の "resources/..."、コードのシーン・コンポーネントのソースの中の "resources/..."、obj → mtl → 画像) だけを書き出す。
//       エンジンが使う物 (Shader / engine / transitions / primitives / ai / ProjectSettings.json と、エンジンのソースに
//       書いてあるファイル (AxisIndicator の originalAxis.obj など)) は常に書き出す。
//       ログに「通るシーン」と、使う物がどのフォルダにあるかを出す
//     名前で探す (前のやり方) : exe と、書き出すファイル (シーンの json・mtl など) の中に
//     ファイル名 / フォルダ名が出てくるかで判断する (コードで名前を組み立てて読むファイルは、名前の一部が
//     出てくれば「使う」にする)。確実ではないので、一覧で確かめて、要る物は「含める」にできる
//   ・文字画像 (フォントを入れない) : フォントファイル (.ttf / .otf / .ttc) を書き出さず、使う文字だけを画像にして書き出す
//     (resources/FontAtlas/ に、フォント・大きさ・太字ごとの画像と fonts.json。書き出したゲームはその画像から文字を描く)
//     集める文字 : 開始シーンから辿ったシーンの UIText (text / bindFormat) と、辿ったスクリプト・ソースの文字列 ("...")、
//       辿った json (シーン以外は中の文字全部)、ローディング画面・エンブレム前の画面の文字、
//       半角の英数字・記号 (いつも)、ひらがな / カタカナ / 全角英数 / 記号 (選べる)、手で足す文字
//     画像は「まとめて 1 枚」「1 文字 1 枚」「両方」から選ぶ。文字のマスの大きさは、1 つの画像の中で全部同じ
//     文字画像モードで再生 : エディタの文字を、書き出したときと同じ文字画像で描く。画像に無い文字は □ になり、一覧に出る
//   ・このウィンドウの設定は UserSettings/PackageSettings.json (人それぞれ。git に上げない)
// ============================================================
#ifdef EGG_EDITOR

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <ShObjIdl.h>
#include "EGGEngine/Core/AppIcon.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "externals/imgui/imgui.h"
#include <externals/nlohmann/json.hpp>
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/Editor/EditorPreferences.h"
#include "EGGEngine/Editor/FileLauncher.h"
#include "EGGEngine/Editor/EditorExportWindow.h"
#include "EGGEngine/Editor/UnsavedChangesDialog.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Editor/ProjectLauncher.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/UI/UIPlatform.h"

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
                // プロジェクト (Unity Hub と同じ : エディタを開き直してランチャーに戻る)
                ImGui::TextDisabled("プロジェクト : %s", ProjectPaths::ProjectName().c_str());
                if (ImGui::MenuItem("プロジェクトを開く / 新規作成... (ランチャー)")) {
                    // 保存していない変更があれば、先に確認する
                    UnsavedChangesDialog::GetInstance()->Request([]() { ProjectLauncher::RelaunchToLauncher(); });
                }
                if (ImGui::MenuItem("プロジェクトのフォルダを開く")) FileLauncher::OpenWithDefaultApp(ProjectPaths::ProjectRoot());
                if (ImGui::MenuItem("Visual Studio で開く (git)")) {
                    std::string error;
                    menuError_ = FileLauncher::OpenFolderInVisualStudio(ProjectPaths::ProjectRoot(), error) ? std::string() : error;
                }
                ImGui::SetItemTooltip("このプロジェクトのフォルダを Visual Studio で開きます。\n"
                    "メニューの「Git」→「Git リポジトリの作成」で、このプロジェクトだけを GitHub に上げられます");
                if (!menuError_.empty()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, 1.0f), "%s", menuError_.c_str());
                ImGui::Separator();
                if (ImGui::MenuItem("パッケージ化...")) Open();
                const std::filesystem::path last = LastOutput();
                ImGui::BeginDisabled(last.empty());
                if (ImGui::MenuItem("書き出したフォルダを開く")) FileLauncher::OpenWithDefaultApp(last);
                ImGui::EndDisabled();
                // エンジンのソースがある所 (EGGEngineDev) だけ : チームに配るエディタを書き出す
                if (EditorExportWindow::Available()) {
                    ImGui::Separator();
                    if (ImGui::MenuItem("エディタを配布用に書き出す...")) EditorExportWindow::GetInstance()->Open();
                }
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
            changed |= InputString("ウィンドウのタイトル", settings_.windowTitle);
            ImGui::SetItemTooltip("書き出したゲームのタイトルバーに出す名前 (例 : LE3Z_00_カマタ_タロウ)。\n"
                "書き出した ProjectSettings.json にだけ書きます。空なら main.cpp の EGGEngine::Initialize の名前 (今 : %s)", WindowTitle().c_str());
            changed |= InputString("exe の名前", settings_.exeName);
            ImGui::SetItemTooltip("「チームNo_ゲームタイトル」の形 (.exe は付けなくてよい)。空ならウィンドウのタイトル");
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
            ImGui::TextDisabled("書き出したゲームの ProjectSettings.json にだけ書きます (Project Settings は変えません)");

            // ---- 中身 ----
            ImGui::SeparatorText("中身");
            changed |= ImGui::Checkbox("書き出す前に 1_Game の中を空にする", &settings_.cleanFolder);
            changed |= ImGui::Checkbox("スクリプトを含める (Assets/Scripts の *.as)", &settings_.includeScripts);
            ImGui::SetItemTooltip("スクリプトのコンポーネント (回復薬・ロックオン・時計・Kit の部品など) を使っているなら必要");
            changed |= ImGui::Checkbox("使っていないリソースを除く (+α)", &settings_.excludeUnused);
            ImGui::SetItemTooltip("下の「リソースの仕分け」の「調べる」で、何が書き出されるか確かめられます");
            ImGui::Indent();
            changed |= ImGui::RadioButton("開始シーンから辿れるシーンで使う物だけ (おすすめ)", &traceChoice_, 1);
            ImGui::SetItemTooltip("開始シーンから、ボタンの ChangeScene やコンポーネントに書かれたシーン名を辿り、通るシーンが使うファイルだけを書き出します\n"
                "(シーンの json・コードのシーンのソース・コンポーネントのソースの中の \"resources/...\" と、モデルの mtl・画像)");
            changed |= ImGui::RadioButton("exe とファイルの中に名前が出てくる物 (前のやり方。多めに残る)", &traceChoice_, 0);
            settings_.traceScenes = traceChoice_ == 1;
            ImGui::Unindent();
            ImGui::EndDisabled();

            // ---- 文字画像 ----
            changed |= DrawBitmapFonts(busy);

            // ---- リソースの仕分け ----
            if (ImGui::CollapsingHeader("リソースの仕分け (使う / 使っていない)")) {
                ImGui::BeginDisabled(busy);
                if (ImGui::Button("調べる")) StartAnalyze();
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::TextDisabled(settings_.traceScenes ? "開始シーンから辿って調べます" : "今の Release の exe と resources から調べます");
                ImGui::BeginDisabled(busy);
                std::lock_guard<std::mutex> lock(mutex_);
                if (!tracedScenes_.empty()) {
                    std::string scenes;
                    for (const auto& s : tracedScenes_) scenes += (scenes.empty() ? "" : ", ") + s;
                    ImGui::TextWrapped("通るシーン : %s", scenes.c_str());
                }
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
            std::string windowTitle;                // 書き出したゲームのタイトルバー (空 = main.cpp の名前)
            std::string startScene;
            std::string startScenePath;
            bool buildRelease = true;
            bool cleanFolder = true;
            bool includeScripts = true;
            bool excludeUnused = false;
            bool traceScenes = true;                // 開始シーンから辿れるシーンで使う物だけ (オフ = 名前で探す)
            std::vector<std::string> forceInclude;  // 使っていないと判断されても書き出すファイル (resources/... の形)
            // 文字画像 (フォントを入れない)
            bool bitmapFonts = false;               // フォントファイルを書き出さず、使う文字を画像にして書き出す
            int bitmapFontLayout = 0;               // 0 = まとめて 1 枚 / 1 = 1 文字 1 枚 / 2 = 両方
            bool charsHiragana = true;              // いつも入れる文字 : ひらがな
            bool charsKatakana = true;              //                  : カタカナ
            bool charsFullwidth = false;            //                  : 全角の英数字・記号 (Ａ１！ など)
            bool charsSymbols = true;               //                  : よく使う記号 (、。「」・…ー〜 など)
            std::string extraChars;                 // 手で足す文字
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

        PackageWindow() { LoadSettings(); traceChoice_ = settings_.traceScenes ? 1 : 0; }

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
        // フォルダの中のファイルを全部 (サブフォルダと、エンジンのフォルダへのリンク (ジャンクション) の中も)。
        //   MSVC の recursive_directory_iterator は follow_directory_symlink でもジャンクション (EngineResources など) の中に入らず、
        //   書き出したゲームにシェーダーが入らない (起動時に落ちる)。is_directory はリンクの先を見るので、自分で辿る。
        //   resources からの相対パスは lexically_relative で作る (fs::relative はリンクの先の本当の場所に直してしまう)
        static std::vector<std::filesystem::path> ListFilesFollowingLinks(const std::filesystem::path& folder) {
            std::vector<std::filesystem::path> files;
            std::vector<std::pair<std::filesystem::path, int>> stack{ { folder, 0 } };
            while (!stack.empty()) {
                const auto [dir, depth] = stack.back();
                stack.pop_back();
                std::error_code ec;
                for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                    const std::filesystem::path path = it->path();
                    std::error_code statusError;
                    if (std::filesystem::is_directory(path, statusError)) {
                        if (depth < 32) stack.push_back({ path, depth + 1 });     // リンクがぐるぐる回っていても止まるように
                    } else if (std::filesystem::is_regular_file(path, statusError)) {
                        files.push_back(path);
                    }
                }
            }
            std::sort(files.begin(), files.end());
            return files;
        }
        static std::string WindowTitle() {
            wchar_t title[256] = {};
            if (HWND hwnd = WindowApp::GetInstance()->GetHwnd()) GetWindowTextW(hwnd, title, 256);
            return WideToUtf8(title);
        }
        // exe の名前 (Windows のファイル名に使えない文字は _ にする)
        std::string ExeFileName() const {
            std::string name = !settings_.exeName.empty() ? settings_.exeName
                : (!settings_.windowTitle.empty() ? settings_.windowTitle : WindowTitle());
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
        // エンジンのソリューション (プロジェクトのフォルダではなく、エンジンのフォルダにある)
        static std::filesystem::path SolutionPath() {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(ProjectPaths::EngineRoot(), ec)) {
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
            const std::filesystem::path dir = sln.empty() ? ProjectPaths::EngineRoot() : sln.parent_path();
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
            str("windowTitle", settings_.windowTitle);
            str("startScene", settings_.startScene);
            str("startScenePath", settings_.startScenePath);
            boolean("buildRelease", settings_.buildRelease);
            boolean("cleanFolder", settings_.cleanFolder);
            boolean("includeScripts", settings_.includeScripts);
            boolean("excludeUnused", settings_.excludeUnused);
            boolean("traceScenes", settings_.traceScenes);
            boolean("bitmapFonts", settings_.bitmapFonts);
            if (j.contains("bitmapFontLayout") && j["bitmapFontLayout"].is_number_integer()) settings_.bitmapFontLayout = (std::clamp)(j["bitmapFontLayout"].get<int>(), 0, 2);
            boolean("charsHiragana", settings_.charsHiragana);
            boolean("charsKatakana", settings_.charsKatakana);
            boolean("charsFullwidth", settings_.charsFullwidth);
            boolean("charsSymbols", settings_.charsSymbols);
            str("extraChars", settings_.extraChars);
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
            j["windowTitle"] = settings_.windowTitle;
            j["startScene"] = settings_.startScene;
            j["startScenePath"] = settings_.startScenePath;
            j["buildRelease"] = settings_.buildRelease;
            j["cleanFolder"] = settings_.cleanFolder;
            j["includeScripts"] = settings_.includeScripts;
            j["excludeUnused"] = settings_.excludeUnused;
            j["traceScenes"] = settings_.traceScenes;
            j["forceInclude"] = settings_.forceInclude;
            j["bitmapFonts"] = settings_.bitmapFonts;
            j["bitmapFontLayout"] = settings_.bitmapFontLayout;
            j["charsHiragana"] = settings_.charsHiragana;
            j["charsKatakana"] = settings_.charsKatakana;
            j["charsFullwidth"] = settings_.charsFullwidth;
            j["charsSymbols"] = settings_.charsSymbols;
            j["extraChars"] = settings_.extraChars;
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
            const std::string preview = settings_.startScene.empty() ? std::string("(未設定 : シーンデータの最初の物)") : settings_.startScene;
            if (ImGui::BeginCombo("シーン", preview.c_str())) {
                if (ImGui::Selectable("(未設定 : シーンデータの最初の物)", settings_.startScene.empty())) {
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
            if (quietLog_) return;      // 文字を集めるために辿り直しているとき (同じログを 2 回出さない)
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
            // (エンジンの物 (EngineResources) は resources の外。書き出しのときに丸ごとコピーする)
            static const char* kDirs[] = { "resources/transitions/" };
            for (const char* d : kDirs) if (p.rfind(d, 0) == 0) return true;
            if (p.size() > 18 && p.compare(p.size() - 18, 18, ".inputactions.json") == 0) return true;     // Input Actions (キー・パッドの割り当て)
            return ext == ".hlsl" || ext == ".hlsli" || p == "resources/projectsettings.json" || p.rfind("resources/projectsettings/", 0) == 0;
        }

        // exe と resources を調べて、resources の各ファイルが使われていそうか決める (名前で探す)
        std::vector<Entry> AnalyzeByNames(const std::filesystem::path& exe) {
            std::vector<Entry> entries;
            std::vector<std::string> lowerPaths, exts;
            std::error_code ec;
            const std::filesystem::path root = ProjectDir();
            // resources の中のエンジンのフォルダ (Shader など) はリンクなので、リンクの先も辿る
            for (const std::filesystem::path& filePath : ListFilesFollowingLinks(root / "resources")) {
                Entry e;
                e.path = Utf8(filePath.lexically_relative(root).generic_u8string());
                e.size = std::filesystem::file_size(filePath, ec);
                entries.push_back(e);
                lowerPaths.push_back(Lower(e.path));
                exts.push_back(Lower(Utf8(filePath.extension())));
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
                // フォルダごと指定されている (例 : "EngineResources/Textures/Intro/" + 名前 で読む)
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

        // ---------------- シーンを辿って仕分ける ----------------
        //   開始シーンから、ボタン (ChangeScene) やコンポーネントに書かれたシーン名を辿って「通るシーン」を集め、
        //   そのシーンが使うファイルだけを「使う」にする
        //     データシーン (*.scene.json) : json の中の "resources/..." と、シーン名の文字
        //     コードのシーン (SceneManager.cpp の kSceneTable) : そのクラスのソース (.h / .cpp と、#include しているプロジェクトのファイル) の中の文字と、
        //       SceneID::Game のような書き方 (RequestChange(SceneID::Result) など)。#ifdef EGG_EDITOR の中 (エディタだけの物) は見ない
        //     コンポーネント : json の "type" と同じ名前のソース (Assets の .as / .h / .cpp) の中の文字
        //     モデル : obj → mtllib の mtl → map_Kd などの画像 (obj / mtl の場所からの相対)。gltf は uri
        //   エンジンが使う物 (Shader / engine / transitions / primitives / ai / ProjectSettings.json) は常に「使う」
        // Release でコンパイルされない所 (#ifdef EGG_EDITOR の中 / #ifndef EGG_EDITOR の #else 側) を空行にする
        //   (エディタだけのデバッグ用のシーン切り替え・テクスチャなどを、書き出す物に数えないため)
        static std::string StripEditorOnly(const std::string& text) {
            struct Frame { int kind; bool parentSkip; };     // kind : +1 = EGG_EDITOR のときだけ、-1 = EGG_EDITOR でないとき、0 = 関係ない
            std::vector<Frame> stack;
            bool skip = false;
            std::string out;
            out.reserve(text.size());
            size_t start = 0;
            while (start < text.size()) {
                size_t end = text.find('\n', start);
                const size_t next = end == std::string::npos ? text.size() : end + 1;
                const std::string line = text.substr(start, next - start);
                start = next;
                size_t p = line.find_first_not_of(" \t");
                if (p != std::string::npos && line[p] == '#') {
                    size_t q = line.find_first_not_of(" \t", p + 1);
                    if (q == std::string::npos) q = line.size();
                    size_t r = q;
                    while (r < line.size() && std::isalpha(static_cast<unsigned char>(line[r]))) ++r;
                    const std::string directive = line.substr(q, r - q);
                    const std::string rest = line.substr(r);
                    const bool mentions = rest.find("EGG_EDITOR") != std::string::npos;
                    if (directive == "if" || directive == "ifdef" || directive == "ifndef") {
                        int kind = 0;
                        if (mentions) {
                            const bool negated = directive == "ifndef" || rest.find('!') != std::string::npos;
                            kind = negated ? -1 : 1;
                        }
                        stack.push_back({ kind, skip });
                        if (kind == 1) skip = true;
                    } else if ((directive == "else" || directive == "elif") && !stack.empty()) {
                        const Frame& f = stack.back();
                        if (f.kind == 1) skip = f.parentSkip;
                        else if (f.kind == -1) skip = true;
                    } else if (directive == "endif" && !stack.empty()) {
                        skip = stack.back().parentSkip;
                        stack.pop_back();
                    }
                    out += skip && directive != "endif" && directive != "else" && directive != "elif" ? std::string("\n") : line;
                    continue;
                }
                out += skip ? std::string(line.size() > 0 && line.back() == '\n' ? "\n" : "") : line;
            }
            return out;
        }
        // ソースの中の文字列リテラル ("...") を取り出す (コメントの中・Release でコンパイルされない所は見ない)。#include "..." も一緒に返す
        //   code : コメントと文字列を除いた残り (SceneID::Game のような書き方を探す用。要らなければ nullptr)
        static void ScanSourceLiterals(const std::string& source, std::vector<std::string>& literals, std::vector<std::string>& includes,
            std::string* code = nullptr) {
            const std::string text = StripEditorOnly(source);
            enum class S { Code, Line, Block, Str, Chr } state = S::Code;
            std::string current;
            bool afterInclude = false;      // 行頭の #include の直後
            for (size_t i = 0; i < text.size(); ++i) {
                const char c = text[i];
                const char n = i + 1 < text.size() ? text[i + 1] : '\0';
                switch (state) {
                case S::Code:
                    if (c == '/' && n == '/') { state = S::Line; ++i; }
                    else if (c == '/' && n == '*') { state = S::Block; ++i; }
                    else if (c == '"') { state = S::Str; current.clear(); }
                    else if (c == '\'') state = S::Chr;
                    else if (c == '#') {
                        size_t j = i + 1;
                        while (j < text.size() && (text[j] == ' ' || text[j] == '\t')) ++j;
                        afterInclude = text.compare(j, 7, "include") == 0;
                    } else if (c == '\n') afterInclude = false;
                    if (code && state == S::Code) code->push_back(c);
                    else if (code) code->push_back(' ');
                    break;
                case S::Line: if (c == '\n') { state = S::Code; afterInclude = false; } break;
                case S::Block: if (c == '*' && n == '/') { state = S::Code; ++i; } break;
                case S::Str:
                    if (c == '\\' && n != '\0') { current.push_back(n); ++i; }
                    else if (c == '"') { (afterInclude ? includes : literals).push_back(current); afterInclude = false; state = S::Code; }
                    else if (c == '\n') state = S::Code;
                    else current.push_back(c);
                    break;
                case S::Chr:
                    if (c == '\\') ++i;
                    else if (c == '\'' || c == '\n') state = S::Code;
                    break;
                }
            }
        }
        // AngelScript のファイルの一番外 (クラス・関数の中でない所) で宣言している名前 (関数・グローバル変数・クラス・enum など)
        //   code : ScanSourceLiterals の code (コメント・文字列を除いた物)。namespace の中も一番外として数える
        //   スクリプトは Assets/Scripts の *.as を全部一緒にコンパイルするので、#include しなくても別のファイルの関数・定数を使える。
        //   その名前を使っているファイルから、宣言しているファイル (OB_Sound.as の OB_PlaySE / OB_SE_DIR など) を辿るのに使う
        static void ScanScriptGlobals(const std::string& code, std::vector<std::string>& names) {
            static const std::set<std::string> kSkip = {
                "if", "for", "while", "switch", "return", "const", "shared", "external", "private", "protected", "final", "abstract",
                "class", "interface", "enum", "namespace", "funcdef", "mixin", "import", "from", "get", "set", "in", "out", "inout" };
            std::vector<bool> stack;        // { の種類 : true = namespace (一番外のまま)
            int depth = 0;                  // namespace 以外の { の深さ
            int parens = 0;                 // ( の深さ (引数の名前は数えない)
            std::string word, prevWord;
            bool pendingNamespace = false;
            auto isId = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
            for (size_t i = 0; i < code.size(); ++i) {
                const char c = code[i];
                if (isId(c)) {
                    size_t j = i;
                    while (j < code.size() && isId(code[j])) ++j;
                    word = code.substr(i, j - i);
                    i = j - 1;
                    if (depth == 0 && parens == 0 && !std::isdigit(static_cast<unsigned char>(word[0])) && !kSkip.count(word)) {
                        // 次の空白でない文字
                        size_t k = j;
                        while (k < code.size() && std::isspace(static_cast<unsigned char>(code[k]))) ++k;
                        const char next = k < code.size() ? code[k] : '\0';
                        const bool declKeyword = prevWord == "class" || prevWord == "interface" || prevWord == "enum" || prevWord == "funcdef";
                        // 関数 (名前の後ろが "(") / 変数 (名前の後ろが "=" ";" ",") / クラスなど (キーワードの後ろの名前)
                        if (declKeyword || next == '(' || (next == '=' && (k + 1 >= code.size() || code[k + 1] != '=')) || next == ';' || next == ',') {
                            if (word.size() >= 3) names.push_back(word);
                        }
                    }
                    if (word == "namespace") pendingNamespace = true;
                    prevWord = word;
                    continue;
                }
                if (c == '{') { stack.push_back(pendingNamespace); if (!pendingNamespace) ++depth; pendingNamespace = false; }
                else if (c == '}') { if (!stack.empty()) { if (!stack.back()) --depth; stack.pop_back(); } }
                else if (c == '(') ++parens;
                else if (c == ')') { if (parens > 0) --parens; }
                else if (c == ';') pendingNamespace = false;
                if (!std::isspace(static_cast<unsigned char>(c))) prevWord.clear();
            }
        }
        // "a/b/../c" → "a/c"、"\" → "/"、"./" を落とす (小文字にはしない)
        static std::string NormalizeRel(std::string p) {
            std::replace(p.begin(), p.end(), '\\', '/');
            std::vector<std::string> parts;
            size_t start = 0;
            for (size_t i = 0; i <= p.size(); ++i) {
                if (i != p.size() && p[i] != '/') continue;
                const std::string part = p.substr(start, i - start);
                start = i + 1;
                if (part.empty() || part == ".") continue;
                if (part == ".." && !parts.empty()) { parts.pop_back(); continue; }
                parts.push_back(part);
            }
            std::string out;
            for (const auto& part : parts) { if (!out.empty()) out += '/'; out += part; }
            return out;
        }

        struct TextHarvest;
        std::vector<Entry> AnalyzeByScenes(TextHarvest* harvest = nullptr) {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path root = ProjectDir();

            // resources のファイル一覧 (小文字のパスで引けるように)
            std::vector<Entry> entries;
            std::unordered_map<std::string, size_t> index;     // 小文字のパス → entries の番号
            for (const fs::path& filePath : ListFilesFollowingLinks(root / "resources")) {
                Entry e;
                e.path = Utf8(filePath.lexically_relative(root).generic_u8string());
                e.size = std::filesystem::file_size(filePath, ec);
                index[Lower(e.path)] = entries.size();
                entries.push_back(e);
            }

            // シーンの一覧 : データシーン (名前 → ファイル) と、コードのシーン (名前 → クラス)
            std::map<std::string, std::string> dataScenes, codeScenes;
            std::map<std::string, std::string> sceneById;      // SceneID の名前 → シーン名
            const std::string kExt = SceneManager::kDataSceneExtension;
            for (const auto& e : entries) {
                const std::string lower = Lower(e.path);
                if (lower.size() <= kExt.size() || lower.compare(lower.size() - kExt.size(), kExt.size(), kExt) != 0) continue;
                const size_t slash = e.path.find_last_of('/');
                const std::string file = slash == std::string::npos ? e.path : e.path.substr(slash + 1);
                dataScenes[file.substr(0, file.size() - kExt.size())] = e.path;
            }
            {
                std::vector<char> bytes;
                if (ReadFileBytes(ProjectPaths::EngineRoot() / "EGGEngine" / "SceneManager" / "SceneManager.cpp", bytes)) {
                    const std::string text(bytes.begin(), bytes.end());
                    static const std::regex kEntry(R"re(\{\s*SceneID::(\w+)\s*,\s*"([^"]+)"\s*,\s*&\s*MakeScene\s*<\s*(\w+)\s*>\s*\})re");
                    for (std::sregex_iterator m(text.begin(), text.end(), kEntry), end; m != end; ++m) {
                        codeScenes[(*m)[2].str()] = (*m)[3].str();
                        sceneById[(*m)[1].str()] = (*m)[2].str();      // SceneID::Game → "Game" (コードで SceneID を書いて切り替える物を辿る)
                    }
                } else {
                    Log("[注意] SceneManager.cpp を読めませんでした (コードのシーンは辿れません)");
                }
            }

            // ゲームのソース (Assets と、プロジェクト直下の .h / .cpp / .as) : 拡張子なしの名前 → ファイル
            std::unordered_map<std::string, std::vector<fs::path>> sources;
            auto addSource = [&](const fs::path& p) {
                const std::string ext = Lower(Utf8(p.extension()));
                if (ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".as") sources[Utf8(p.stem())].push_back(p);
            };
            for (auto it = fs::recursive_directory_iterator(root / "Assets", ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (it->is_regular_file(ec)) addSource(it->path());
            }
            for (const auto& e : fs::directory_iterator(root, ec)) if (e.is_regular_file(ec)) addSource(e.path());

            // スクリプト (*.as) の一番外で宣言している名前 → そのファイル (別のファイルの関数・定数を使っている所から辿る)
            //   同じ名前が多くのファイルにある物 (よくある名前) は辿らない (何でも含めてしまわないように)
            std::unordered_map<std::string, std::vector<fs::path>> scriptGlobals;
            for (const auto& [stem, files] : sources) {
                for (const fs::path& file : files) {
                    if (Lower(Utf8(file.extension())) != ".as") continue;
                    std::vector<char> bytes;
                    if (!ReadFileBytes(file, bytes)) continue;
                    std::vector<std::string> literals, includes, names;
                    std::string code;
                    ScanSourceLiterals(std::string(bytes.begin(), bytes.end()), literals, includes, &code);
                    ScanScriptGlobals(code, names);
                    std::sort(names.begin(), names.end());
                    names.erase(std::unique(names.begin(), names.end()), names.end());
                    for (const auto& n : names) scriptGlobals[n].push_back(file);
                }
            }
            for (auto it = scriptGlobals.begin(); it != scriptGlobals.end();) {
                if (it->second.size() > 3) it = scriptGlobals.erase(it); else ++it;
            }

            std::vector<bool> used(entries.size(), false);
            std::deque<size_t> fileQueue;
            std::deque<std::string> sceneQueue;
            std::set<std::string> visitedScenes;
            std::vector<std::string> sceneOrder;
            std::set<std::string> scannedSources;
            std::set<std::string> missing;

            // データシーンのファイル (小文字) → シーン名 (コードからファイルの場所で開くシーンも「通るシーン」に数えるため)
            std::unordered_map<std::string, std::string> sceneByPath;
            for (const auto& [name, path] : dataScenes) sceneByPath[Lower(path)] = name;
            auto useIndex = [&](size_t i) {
                if (used[i]) return;
                used[i] = true;
                fileQueue.push_back(i);
                if (auto s = sceneByPath.find(Lower(entries[i].path)); s != sceneByPath.end() && visitedScenes.insert(s->second).second) sceneOrder.push_back(s->second);
            };
            // "resources/..." の参照 (ファイルか、フォルダごと)
            auto useRef = [&](const std::string& ref) {
                const std::string p = Lower(NormalizeRel(ref));
                if (p.rfind("resources/", 0) != 0) return;
                if (auto it = index.find(p); it != index.end()) { useIndex(it->second); return; }
                // フォルダ (コードで名前を組み立てて読む所)。"resources/" だけのような広すぎるものは見ない
                const std::string dir = p + "/";
                if (std::count(dir.begin(), dir.end(), '/') < 2 || dir.size() <= std::string("resources/").size() + 1) return;
                bool any = false;
                for (const auto& [lower, i] : index) if (lower.rfind(dir, 0) == 0) { useIndex(i); any = true; }
                if (!any && p.find('.') != std::string::npos) missing.insert(ref);
            };
            auto useScene = [&](const std::string& name) {
                if (name.empty() || visitedScenes.count(name)) return;
                if (auto d = dataScenes.find(name); d != dataScenes.end()) { useRef(d->second); return; }   // ファイルを使う → useIndex で数える
                if (!codeScenes.count(name)) return;
                visitedScenes.insert(name);
                sceneOrder.push_back(name);
                sceneQueue.push_back(name);
            };
            // 文字 1 つ : resources のパスか、シーン名か
            auto useText = [&](const std::string& s) {
                if (s.size() > 10 && Lower(s.substr(0, 10)) == "resources/") useRef(s);
                else if (dataScenes.count(s) || codeScenes.count(s)) useScene(s);
                else if (s.rfind("primitive:", 0) == 0) {
                    // プリミティブの modelPath (primitive:Tube?...&tex=resources/...) のテクスチャ。%XX はもとの文字に戻す
                    const size_t at = s.find("tex=");
                    if (at != std::string::npos && (s[at - 1] == '?' || s[at - 1] == '&')) {
                        const size_t end = s.find('&', at);
                        const std::string raw = s.substr(at + 4, end == std::string::npos ? std::string::npos : end - at - 4);
                        std::string tex;
                        for (size_t i = 0; i < raw.size(); ++i) {
                            if (raw[i] == '%' && i + 2 < raw.size()) { tex += static_cast<char>(std::strtol(raw.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
                            else tex += raw[i];
                        }
                        useRef(tex);
                    }
                }
            };
            // ソース 1 つ (と、#include しているプロジェクトのファイル・同じ名前の .h / .cpp)
            std::function<void(const fs::path&)> scanSource = [&](const fs::path& file) {
                const std::string key = Lower(Utf8(file.lexically_normal()));
                if (!scannedSources.insert(key).second) return;
                std::vector<char> bytes;
                if (!ReadFileBytes(file, bytes)) return;
                std::vector<std::string> literals, includes;
                std::string code;
                ScanSourceLiterals(std::string(bytes.begin(), bytes.end()), literals, includes, &code);
                // SceneID::Game のような書き方 (RequestChange(SceneID::Result) など) で切り替える先
                static const std::regex kSceneId(R"(SceneID\s*::\s*(\w+))");
                for (std::sregex_iterator m(code.begin(), code.end(), kSceneId), end; m != end; ++m) {
                    if (auto s = sceneById.find((*m)[1].str()); s != sceneById.end()) useScene(s->second);
                }
                if (harvest) for (const auto& s : literals) harvest->AddText(s);     // 文字画像に入れる文字
                // スクリプト : 別のファイルで宣言している関数・定数・クラスを使っていたら、そのファイルも (OB_PlaySE → OB_Sound.as など)
                if (Lower(Utf8(file.extension())) == ".as") {
                    std::set<std::string> idents;
                    for (size_t i = 0; i < code.size();) {
                        if (std::isalpha(static_cast<unsigned char>(code[i])) || code[i] == '_') {
                            size_t j = i;
                            while (j < code.size() && (std::isalnum(static_cast<unsigned char>(code[j])) || code[j] == '_')) ++j;
                            idents.insert(code.substr(i, j - i));
                            i = j;
                        } else ++i;
                    }
                    for (const auto& id : idents) {
                        if (auto g = scriptGlobals.find(id); g != scriptGlobals.end()) for (const fs::path& other : g->second) scanSource(other);
                    }
                }
                for (const auto& s : literals) {
                    useText(s);
                    // "名前.obj" のようなフォルダの無い名前は resources の直下 (Model::CreateFromOBJ の既定の場所)
                    if (s.find('/') == std::string::npos && s.find('\\') == std::string::npos && s.find('.') != std::string::npos) {
                        if (auto f = index.find("resources/" + Lower(s)); f != index.end()) useIndex(f->second);
                    }
                }
                for (const auto& inc : includes) {
                    const std::string norm = NormalizeRel(inc);
                    if (Lower(norm).rfind("eggengine/", 0) == 0 || Lower(norm).rfind("externals/", 0) == 0) continue;   // エンジン・外部ライブラリは見ない
                    for (const fs::path& candidate : { file.parent_path() / FromUtf8(norm), root / FromUtf8(norm) }) {
                        if (fs::is_regular_file(candidate, ec)) { scanSource(candidate); break; }
                    }
                }
                // ヘッダなら実装 (.cpp) も
                if (auto it = sources.find(Utf8(file.stem())); it != sources.end()) for (const auto& sibling : it->second) scanSource(sibling);
            };
            // json の中身を全部見る ("type" はコンポーネントの名前 → そのソースも見る)
            std::function<void(const nlohmann::json&, const std::string&)> walk = [&](const nlohmann::json& j, const std::string& key) {
                if (j.is_object()) { for (auto it = j.begin(); it != j.end(); ++it) walk(it.value(), it.key()); return; }
                if (j.is_array()) { for (const auto& v : j) walk(v, key); return; }
                if (!j.is_string()) return;
                const std::string s = j.get<std::string>();
                // オブジェクトの名前・タグがたまたまシーン名と同じでも、シーンへは行かない
                if (key == "name" || key == "tag") { if (s.size() > 10 && Lower(s.substr(0, 10)) == "resources/") useRef(s); }
                else useText(s);
                if (key == "type") if (auto it = sources.find(s); it != sources.end()) for (const auto& file : it->second) scanSource(file);
            };

            // 常に使う物
            for (size_t i = 0; i < entries.size(); ++i) {
                const std::string lower = Lower(entries[i].path);
                const std::string ext = Lower(Utf8(fs::path(FromUtf8(entries[i].path)).extension()));
                if (IsAlwaysNeeded(lower, ext) || lower.rfind("resources/ai/", 0) == 0) useIndex(i);
            }

            // エンジン (Editor 以外) のソースに書いてあるファイル (AxisIndicator の originalAxis.obj など。起動時に読む物)
            //   "resources/..." はそのファイル、"名前.obj" のようにフォルダの無い名前は resources の直下 (CreateFromOBJ の既定の場所) として探す。
            //   ファイルがある物だけ (フォルダの指定は見ない)。json は中を辿るとシーンなどへ広がるので含めない (要る json は Shader / engine などのフォルダにある)
            const fs::path engineRoot = ProjectPaths::EngineRoot();
            for (auto it = fs::recursive_directory_iterator(engineRoot / "EGGEngine", ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (!it->is_regular_file(ec)) continue;
                const std::string rel = Lower(Utf8(fs::relative(it->path(), engineRoot, ec).generic_u8string()));
                if (rel.find("/editor/") != std::string::npos) continue;            // エディタだけで使う物
                const std::string ext = Lower(Utf8(it->path().extension()));
                if (ext != ".h" && ext != ".cpp") continue;
                std::vector<char> bytes;
                if (!ReadFileBytes(it->path(), bytes)) continue;
                std::vector<std::string> literals, includes;
                ScanSourceLiterals(std::string(bytes.begin(), bytes.end()), literals, includes);
                for (const auto& s : literals) {
                    if (s.size() < 5 || s.size() > 200 || s.find('%') != std::string::npos) continue;
                    const std::string lower = Lower(NormalizeRel(s));
                    if (lower.size() >= 5 && lower.compare(lower.size() - 5, 5, ".json") == 0) continue;
                    if (lower.rfind("resources/", 0) == 0) {
                        if (auto f = index.find(lower); f != index.end()) useIndex(f->second);
                    } else if (lower.find('/') == std::string::npos && lower.find('.') != std::string::npos) {
                        if (auto f = index.find("resources/" + lower); f != index.end()) useIndex(f->second);
                    }
                }
            }

            // 開始シーン
            std::string start = settings_.startScene;
            if (!settings_.startScenePath.empty()) {
                for (const auto& [name, path] : dataScenes) if (Lower(path) == Lower(NormalizeRel(settings_.startScenePath))) start = name;
            }
            if (start.empty()) start = ProjectSettings::Get().startScene;
            useScene(start);
            if (visitedScenes.empty()) Log("[注意] 開始シーン「" + start + "」が見つかりません");

            // 辿る (シーン → ファイル → その中の参照 … が増えなくなるまで)
            while (!sceneQueue.empty() || !fileQueue.empty()) {
                while (!sceneQueue.empty()) {
                    const std::string name = sceneQueue.front();
                    sceneQueue.pop_front();
                    // コードのシーン : クラスのソース
                    if (auto it = sources.find(codeScenes[name]); it != sources.end()) for (const auto& file : it->second) scanSource(file);
                    else Log("[注意] コードのシーン「" + name + "」のソース (" + codeScenes[name] + ".h / .cpp) が見つかりません");
                }
                if (fileQueue.empty()) break;
                const size_t i = fileQueue.front();
                fileQueue.pop_front();
                const std::string rel = entries[i].path;
                const std::string lower = Lower(rel);
                const size_t slash = rel.find_last_of('/');
                const std::string dir = slash == std::string::npos ? std::string() : rel.substr(0, slash + 1);
                const fs::path file = root / FromUtf8(rel);
                auto endsWith = [&lower](const char* ext) { const size_t n = std::strlen(ext); return lower.size() >= n && lower.compare(lower.size() - n, n, ext) == 0; };
                if (endsWith(".hlsl") || endsWith(".hlsli")) continue;
                if (endsWith(".json") || endsWith(".gltf")) {
                    std::ifstream in(file, std::ios::binary);
                    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
                    if (j.is_discarded()) continue;
                    walk(j, std::string());
                    if (harvest) harvest->AddJson(j, lower.size() > kExt.size() && lower.compare(lower.size() - kExt.size(), kExt.size(), kExt) == 0);
                    if (endsWith(".gltf")) {
                        // 画像・bin はこのファイルの場所からの相対
                        std::function<void(const nlohmann::json&)> uris = [&](const nlohmann::json& v) {
                            if (v.is_object()) {
                                for (auto it = v.begin(); it != v.end(); ++it) {
                                    if (it.key() == "uri" && it.value().is_string()) {
                                        const std::string uri = it.value().get<std::string>();
                                        if (uri.rfind("data:", 0) != 0) useRef(dir + uri);
                                    } else uris(it.value());
                                }
                            } else if (v.is_array()) for (const auto& x : v) uris(x);
                        };
                        uris(j);
                    }
                } else if (endsWith(".obj") || endsWith(".mtl")) {
                    std::ifstream in(file);
                    std::string line;
                    while (std::getline(in, line)) {
                        if (!line.empty() && line.back() == '\r') line.pop_back();
                        size_t b = line.find_first_not_of(" \t");
                        if (b == std::string::npos) continue;
                        line = line.substr(b);
                        if (line.rfind("mtllib", 0) == 0 && line.size() > 7) {
                            useRef(dir + line.substr(7));      // 名前に空白があってもよいよう、残り全部
                        } else if (line.rfind("map_", 0) == 0 || line.rfind("bump", 0) == 0 || line.rfind("norm", 0) == 0 || line.rfind("disp", 0) == 0) {
                            const size_t last = line.find_last_of(" \t");
                            if (last != std::string::npos) useRef(dir + line.substr(last + 1));    // オプション (-s 5 5 1 など) の後ろの最後がファイル名
                        }
                    }
                }
            }

            {
                std::lock_guard<std::mutex> lock(mutex_);
                tracedScenes_ = sceneOrder;
            }
            std::string sceneLine;
            for (const auto& s : sceneOrder) sceneLine += (sceneLine.empty() ? "" : ", ") + s;
            Log("通るシーン : " + sceneLine);
            for (const auto& m : missing) Log("[注意] 見つからないファイル : " + m);
            // エンジン用以外で使うファイルが、どのフォルダにあるか (ゲームのフォルダにまとまっているか確かめる用)
            std::map<std::string, std::vector<std::string>> byFolder;
            for (size_t i = 0; i < entries.size(); ++i) {
                entries[i].needed = used[i];
                if (!used[i]) continue;
                const std::string lower = Lower(entries[i].path);
                const std::string ext = Lower(Utf8(fs::path(FromUtf8(entries[i].path)).extension()));
                if (IsAlwaysNeeded(lower, ext) || lower.rfind("resources/ai/", 0) == 0) continue;
                const size_t second = entries[i].path.find('/', 10);
                byFolder[second == std::string::npos ? std::string("resources (直下)") : entries[i].path.substr(0, second)].push_back(entries[i].path);
            }
            for (const auto& [folder, files] : byFolder) {
                Log("  " + folder + " : " + std::to_string(files.size()) + " ファイル");
                if (files.size() <= 6) for (const auto& f : files) Log("      " + f);
            }
            std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.path < b.path; });
            return entries;
        }

        std::vector<Entry> Analyze(const std::filesystem::path& exe) {
            if (settings_.traceScenes) return AnalyzeByScenes();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                tracedScenes_.clear();
            }
            return AnalyzeByNames(exe);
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

        // ---------------- 文字画像 ----------------
        // 集めた文字と、使うフォント (フォント名, フォントファイル, 大きさ, 太字)
        struct TextHarvest {
            std::set<uint32_t> chars;
            std::set<std::tuple<std::string, std::string, int, bool>> faces;

            void AddCodepoint(uint32_t cp) {
                if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp < 0xA0) || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF || cp == 0xFEFF) return;
                chars.insert(cp);
            }
            void AddText(const std::string& s) {
                for (size_t i = 0; i < s.size();) {
                    const uint8_t c = static_cast<uint8_t>(s[i]);
                    int extra = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
                    if (extra < 0 || i + static_cast<size_t>(extra) >= s.size() + (extra == 0 ? 1 : 0)) { ++i; continue; }
                    uint32_t cp = extra == 0 ? c : extra == 1 ? (c & 0x1Fu) : extra == 2 ? (c & 0x0Fu) : (c & 0x07u);
                    bool ok = true;
                    for (int k = 1; k <= extra; ++k) {
                        const uint8_t d = static_cast<uint8_t>(s[i + k]);
                        if ((d & 0xC0) != 0x80) { ok = false; break; }
                        cp = (cp << 6) | (d & 0x3Fu);
                    }
                    if (!ok) { ++i; continue; }
                    i += static_cast<size_t>(extra) + 1;
                    AddCodepoint(cp);
                }
            }
            void AddRange(uint32_t first, uint32_t last) { for (uint32_t cp = first; cp <= last; ++cp) AddCodepoint(cp); }
            // シーンの json の文字の欄で、画面に出るかもしれない物か (ファイルのパス・プリミティブの指定・オブジェクトの名前は除く)
            //   スクリプトのコンポーネントの欄 (TU_Tutorial の step1Title など) は、スクリプトが UIText に入れて出すので入れる
            static bool IsSceneDisplayText(const std::string& key, const std::string& s) {
                if (key == "name" || key == "tag" || key == "type" || key == "guid" || key == "id") return false;
                if (s.size() >= 10 && Lower(s.substr(0, 10)) == "resources/") return false;
                if (s.rfind("primitive:", 0) == 0) return false;
                return true;
            }
            // json : シーンなら UIText と、画面に出るかもしれない文字の欄 (IsSceneDisplayText)、それ以外 (データの表など) は中の文字全部
            void AddJson(const nlohmann::json& j, bool scene, const std::string& parentKey = std::string()) {
                if (j.is_object()) {
                    const auto type = j.find("type");
                    if (type != j.end() && type->is_string() && type->get<std::string>() == "UIText") {
                        auto str = [&j](const char* key, const std::string& fallback) {
                            const auto it = j.find(key);
                            return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
                        };
                        AddText(str("text", "New Text"));
                        AddText(str("bindFormat", ""));
                        float size = 36.0f;
                        if (const auto it = j.find("fontSize"); it != j.end() && it->is_number()) size = it->get<float>();
                        bool bold = false;
                        if (const auto it = j.find("bold"); it != j.end() && it->is_boolean()) bold = it->get<bool>();
                        faces.insert({ str("font", "Yu Gothic UI"), str("fontFile", ""), (std::max)(1, static_cast<int>(std::lround(size))), bold });
                    }
                    for (auto it = j.begin(); it != j.end(); ++it) {
                        if (it.value().is_string()) {
                            const std::string& v = it.value().get<std::string>();
                            if (!scene || IsSceneDisplayText(it.key(), v)) AddText(v);
                        } else {
                            AddJson(it.value(), scene, it.key());
                        }
                    }
                } else if (j.is_array()) {
                    for (const auto& v : j) {
                        if (v.is_string()) { if (!scene || IsSceneDisplayText(parentKey, v.get<std::string>())) AddText(v.get<std::string>()); }
                        else AddJson(v, scene, parentKey);
                    }
                }
            }
        };

        static bool IsFontFile(const std::string& path) {
            const std::string ext = Lower(Utf8(std::filesystem::path(FromUtf8(path)).extension()));
            return ext == ".ttf" || ext == ".otf" || ext == ".ttc";
        }

        static std::string CodepointUtf8(uint32_t cp) {
            std::string out;
            if (cp < 0x80) out.push_back(static_cast<char>(cp));
            else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
            else if (cp < 0x10000) {
                out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else {
                out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
            return out;
        }

        // 文字画像に入れる文字と、使うフォントを集める (別のスレッドで呼ぶ)
        void CollectText(TextHarvest& h) {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path root = ProjectDir();
            if (settings_.traceScenes) {
                // 開始シーンから辿る (リソースの仕分けと同じ辿り方)
                quietLog_ = true;
                AnalyzeByScenes(&h);
                quietLog_ = false;
            } else {
                // 全部のシーンと、全部のソース
                const std::string kExt = SceneManager::kDataSceneExtension;
                for (const fs::path& filePath : ListFilesFollowingLinks(root / "resources")) {
                    const std::string lower = Lower(Utf8(filePath.filename()));
                    if (lower.size() <= kExt.size() || lower.compare(lower.size() - kExt.size(), kExt.size(), kExt) != 0) continue;
                    std::ifstream in(filePath, std::ios::binary);
                    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
                    if (!j.is_discarded()) h.AddJson(j, true);
                }
                auto scan = [&](const fs::path& p) {
                    const std::string ext = Lower(Utf8(p.extension()));
                    if (ext != ".h" && ext != ".hpp" && ext != ".cpp" && ext != ".as") return;
                    std::vector<char> bytes;
                    if (!ReadFileBytes(p, bytes)) return;
                    std::vector<std::string> literals, includes;
                    ScanSourceLiterals(std::string(bytes.begin(), bytes.end()), literals, includes);
                    for (const auto& s : literals) h.AddText(s);
                };
                for (auto it = fs::recursive_directory_iterator(root / "Assets", ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (ec) break;
                    if (it->is_regular_file(ec)) scan(it->path());
                }
                for (const auto& e : fs::directory_iterator(root, ec)) if (e.is_regular_file(ec)) scan(e.path());
            }

            // エンジンの画面 (ローディング画面・エンブレムの前の画面。EngineScreens.cpp と同じフォント)
            const ProjectSettings& ps = ProjectSettings::Get();
            if (ps.loadingScreen.enabled) {
                if (!ps.loadingScreen.text.empty()) { h.AddText(ps.loadingScreen.text); h.faces.insert({ "Yu Gothic UI", "", 34, true }); }
                if (!ps.loadingScreen.tips.empty()) {
                    for (const auto& tip : ps.loadingScreen.tips) h.AddText(tip);
                    h.faces.insert({ "Yu Gothic UI", "", 24, false });
                }
            }
            if (ps.bootScreen.enabled) {
                for (const BootPreScreen& screen : ps.bootScreen.preScreens) {
                    if (!screen.enabled) continue;
                    for (const BootPreScreenText& t : screen.texts) {
                        if (t.text.empty()) continue;
                        h.AddText(t.text);
                        h.faces.insert({ t.font.empty() ? std::string("Yu Gothic UI") : t.font, t.fontFile, (std::max)(1, static_cast<int>(std::lround(t.size))), t.bold });
                    }
                }
            }

            // いつも入れる文字
            h.AddRange(0x20, 0x7E);                         // 半角の英数字・記号 (数字・スコアなど)
            h.AddCodepoint(0x3000);                         // 全角の空白
            if (settings_.charsHiragana) { h.AddRange(0x3041, 0x3096); h.AddRange(0x309B, 0x309E); h.AddCodepoint(0x30FC); }
            if (settings_.charsKatakana) { h.AddRange(0x30A1, 0x30FA); h.AddRange(0x30FC, 0x30FE); }
            if (settings_.charsFullwidth) h.AddRange(0xFF01, 0xFF5E);
            if (settings_.charsSymbols) h.AddText("、。，．・：；？！゛゜´｀¨＾￣＿ヽヾゝゞ〃仝々〆〇ー―‐／＼～∥｜…‥‘’“”（）〔〕［］｛｝〈〉《》「」『』【】＋－±×÷＝≠＜＞≦≧∞∴♂♀°′″℃￥＄￠￡％＃＆＊＠§☆★○●◎◇◆□■△▲▽▼※〒→←↑↓〓〜♪");
            h.AddText(settings_.extraChars);
        }

        // 集めた文字で、フォントごとに文字画像を作る (別のスレッドで呼ぶ)
        std::shared_ptr<UIPlatform::BitmapFontSet> BakeFonts(const TextHarvest& h, std::string& error) {
            auto set = std::make_shared<UIPlatform::BitmapFontSet>();
            const std::vector<uint32_t> chars(h.chars.begin(), h.chars.end());
            std::set<std::tuple<std::string, int, bool>> done;
            for (const auto& [font, fontFile, size, bold] : h.faces) {
                std::string family = font;
                if (!fontFile.empty()) {
                    const std::string loaded = UIPlatform::LoadFontFile(fontFile);
                    if (loaded.empty()) Log("[注意] フォントファイルを読めませんでした : " + fontFile + " (「" + font + "」で作ります)");
                    else { family = loaded; set->fontFiles[fontFile] = loaded; }
                }
                if (!done.insert({ family, size, bold }).second) continue;
                UIPlatform::BitmapFontFace face;
                std::string bakeError;
                if (!UIPlatform::BakeBitmapFontFace(family, size, bold, chars, face, bakeError)) {
                    error = family + " " + std::to_string(size) + "px : " + bakeError;
                    return nullptr;
                }
                char line[256];
                std::snprintf(line, sizeof(line), "  %s %dpx%s : %d x %d (1 文字 %d x %d)", family.c_str(), size, bold ? " 太字" : "",
                    face.imageWidth, face.imageHeight, face.cellWidth, face.cellHeight);
                Log(line);
                if (!face.notInFont.empty()) {
                    std::string list;
                    for (size_t i = 0; i < face.notInFont.size() && i < 40; ++i) list += CodepointUtf8(face.notInFont[i]);
                    if (face.notInFont.size() > 40) list += " …";
                    Log("    [注意] このフォントに無い文字 " + std::to_string(face.notInFont.size()) + " 個 (Windows が別のフォントで描きました) : " + list);
                }
                set->faces.push_back(std::move(face));
            }
            if (set->faces.empty()) { error = "文字を使う物 (UIText など) が見つかりませんでした"; return nullptr; }
            return set;
        }

        void StartBitmapPreview() {
            if (running_.exchange(true)) return;
            if (worker_.joinable()) worker_.join();
            finished_ = false;
            worker_ = std::thread([this] {
                SetStatus("文字を集めて、文字画像を作っています...");
                Log("---- 文字画像モード : 文字を集めます ----");
                TextHarvest harvest;
                CollectText(harvest);
                std::string error;
                std::shared_ptr<const UIPlatform::BitmapFontSet> set = BakeFonts(harvest, error);
                if (!set) Log("[エラー] 文字画像を作れませんでした : " + error);
                std::string chars;
                for (uint32_t cp : harvest.chars) chars += CodepointUtf8(cp);
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    pendingPreview_ = set;
                    previewReady_ = true;
                    harvestSummary_ = set ? std::to_string(set->faces.size()) + " 種類のフォント / " + std::to_string(harvest.chars.size()) + " 文字" : std::string("作れませんでした");
                    harvestChars_ = chars;
                }
                SetStatus("");
                running_ = false;
            });
        }

        // 「文字画像」の欄
        bool DrawBitmapFonts(bool busy) {
            bool changed = false;
            // 作り終わった文字画像をエディタに渡す (メインのスレッドで)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (previewReady_) {
                    previewReady_ = false;
                    UIPlatform::ClearMissingGlyphs();
                    UIPlatform::SetBitmapFontSet(previewOn_ ? pendingPreview_ : nullptr);
                    if (!pendingPreview_) previewOn_ = false;
                    pendingPreview_.reset();
                }
            }
            ImGui::SeparatorText("文字画像 (フォントを入れない)");
            ImGui::BeginDisabled(busy);
            changed |= ImGui::Checkbox("フォントを文字画像にして書き出す (フォントファイルは書き出さない)", &settings_.bitmapFonts);
            ImGui::SetItemTooltip("開始シーンから辿れるシーンの文字 (UIText・スクリプトの文字列) を集めて、\n"
                "フォント・大きさ・太字ごとに画像にします (%s)。書き出したゲームは、フォントの代わりにこの画像で文字を描きます\n"
                "文字ごとのアニメーション・縁取り・<color=#...> もそのまま使えます", UIPlatform::kBitmapFontFolder);
            ImGui::Indent();
            ImGui::TextUnformatted("画像の分け方");
            ImGui::SameLine();
            changed |= ImGui::RadioButton("まとめて 1 枚", &settings_.bitmapFontLayout, 0);
            ImGui::SameLine();
            changed |= ImGui::RadioButton("1 文字 1 枚", &settings_.bitmapFontLayout, 1);
            ImGui::SameLine();
            changed |= ImGui::RadioButton("両方", &settings_.bitmapFontLayout, 2);
            ImGui::SetItemTooltip("まとめて 1 枚 : フォント・大きさごとに 1 枚 (Face00_Yu_Gothic_UI_20.png)\n"
                "1 文字 1 枚 : フォント・大きさごとのフォルダに U+XXXX.png (XXXX は文字の番号)\n"
                "どちらも、1 枚の中の文字のマスの大きさは全部同じです");
            ImGui::TextUnformatted("いつも入れる文字 (半角の英数字・記号は必ず入ります)");
            changed |= ImGui::Checkbox("ひらがな", &settings_.charsHiragana);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("カタカナ", &settings_.charsKatakana);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("全角の英数字", &settings_.charsFullwidth);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("記号 (、。「」…★→ など)", &settings_.charsSymbols);
            if (!extraBufferLoaded_) {
                std::snprintf(extraBuffer_, sizeof(extraBuffer_), "%s", settings_.extraChars.c_str());
                extraBufferLoaded_ = true;
            }
            ImGui::TextUnformatted("足す文字 (コードで組み立てる文字・名前の入力などで使う文字を、そのまま書く)");
            if (ImGui::InputTextMultiline("##extraChars", extraBuffer_, sizeof(extraBuffer_), ImVec2(-1.0f, ImGui::GetTextLineHeight() * 3.5f))) {
                settings_.extraChars = extraBuffer_;
                changed = true;
            }
            ImGui::Unindent();
            ImGui::EndDisabled();

            // ---- 文字画像モードで再生 ----
            ImGui::BeginDisabled(busy);
            bool preview = previewOn_;
            if (ImGui::Checkbox("文字画像モードで再生 (エディタ)", &preview)) {
                previewOn_ = preview;
                if (preview) StartBitmapPreview();
                else { UIPlatform::SetBitmapFontSet(nullptr); UIPlatform::ClearMissingGlyphs(); }
            }
            ImGui::SetItemTooltip("オンの間、エディタの文字を全部、書き出したときと同じ文字画像で描きます (フォントを使いません)\n"
                "画像に無い文字は □ になり、下の一覧と Console に出ます。1 周遊んで、足りない文字が無いか確かめてください");
            if (previewOn_) {
                ImGui::SameLine();
                if (ImGui::Button("集め直す")) StartBitmapPreview();
                ImGui::SetItemTooltip("文字・設定を変えたら、集め直して作り直します");
            }
            ImGui::EndDisabled();
            std::string summary, chars;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                summary = harvestSummary_;
                chars = harvestChars_;
            }
            if (previewOn_ && !summary.empty()) {
                ImGui::TextDisabled("文字画像 : %s%s", summary.c_str(), UIPlatform::IsBitmapFontActive() ? "" : " (作っています...)");
                if (!chars.empty() && ImGui::TreeNode("集めた文字")) {
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextUnformatted(chars.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::TreePop();
                }
            }
            const std::vector<UIPlatform::MissingGlyph> missing = UIPlatform::GetMissingGlyphs();
            if (!missing.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "文字画像に無い文字 : %d 個", static_cast<int>(missing.size()));
                ImGui::SameLine();
                if (ImGui::Button("足す文字に入れる")) {
                    std::set<uint32_t> have;
                    for (const auto& m : missing) {
                        if (!have.insert(m.codepoint).second) continue;
                        const std::string c = CodepointUtf8(m.codepoint);
                        if (settings_.extraChars.find(c) == std::string::npos) settings_.extraChars += c;
                    }
                    std::snprintf(extraBuffer_, sizeof(extraBuffer_), "%s", settings_.extraChars.c_str());
                    UIPlatform::ClearMissingGlyphs();
                    changed = true;
                    if (previewOn_ && !busy) StartBitmapPreview();
                }
                ImGui::SetItemTooltip("足りない文字を「足す文字」に入れて、文字画像を作り直します");
                ImGui::SameLine();
                if (ImGui::Button("一覧を消す")) UIPlatform::ClearMissingGlyphs();
                if (ImGui::BeginChild("MissingGlyphs", ImVec2(0.0f, 110.0f), ImGuiChildFlags_Borders)) {
                    for (const auto& m : missing) {
                        ImGui::Text("「%s」 U+%04X   %s %dpx   … %s", CodepointUtf8(m.codepoint).c_str(), m.codepoint, m.font.c_str(), m.pixelSize, m.text.c_str());
                    }
                }
                ImGui::EndChild();
            }
            return changed;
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
            if (settings_.buildRelease && SolutionPath().empty()) {
                // 配布したエディタ (エンジンのソースが無い) : 一緒に入っている Release の exe をそのまま使う
                Log("エンジンのソースが無いので、ビルドせずに、エディタと一緒に入っている Release の exe で書き出します");
            } else if (settings_.buildRelease && !BuildRelease()) {
                return false;
            }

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
            // exe のアイコン (Project Settings の App Icon)。エクスプローラーとタスクバーに出る
            if (const std::string& icon = ProjectSettings::Get().appIcon; !icon.empty()) {
                if (!fs::is_regular_file(root / FromUtf8(icon), ec)) {
                    Log("[注意] アイコンの画像がありません : " + icon);
                } else if (AppIcon::WriteToExe(out / FromUtf8(ExeFileName()), Utf8(root / FromUtf8(icon)), error)) {
                    Log("アイコン : " + icon + " (エクスプローラーで古いアイコンのままなら、少し待つか、別の名前のフォルダで見てください)");
                } else {
                    Log("[注意] exe にアイコンを付けられませんでした : " + error);
                }
            }
            int dlls = 0;
            for (const auto& e : fs::directory_iterator(exe.parent_path(), ec)) {
                if (!e.is_regular_file(ec) || Lower(Utf8(e.path().extension())) != ".dll") continue;
                if (CopyOne(e.path(), out / e.path().filename(), error)) { Log("dll : " + Utf8(e.path().filename())); ++dlls; }
            }
            if (dlls == 0) Log("[注意] exe の隣に DLL がありません (dxcompiler.dll / dxil.dll が無いと起動できません)");

            // resources
            int copied = 0, skipped = 0, skippedFonts = 0;
            uint64_t bytes = 0;
            for (const fs::path& filePath : ListFilesFollowingLinks(root / "resources")) {
                const std::string rel = Utf8(filePath.lexically_relative(root).generic_u8string());
                if (settings_.bitmapFonts && IsFontFile(rel)) { ++skippedFonts; continue; }     // 文字画像にするので、フォントは入れない
                if (settings_.excludeUnused && !IsForced(rel)) {
                    const auto found = std::find_if(entries.begin(), entries.end(), [&rel](const Entry& e) { return e.path == rel; });
                    if (found != entries.end() && !found->needed) { ++skipped; continue; }
                }
                if (!CopyOne(filePath, out / FromUtf8(rel), error)) { Log("[エラー] " + rel + " : " + error); return false; }
                ++copied;
                bytes += std::filesystem::file_size(filePath, ec);
                if (copied % 50 == 0) SetStatus("書き出しています... (" + std::to_string(copied) + " ファイル)");
            }
            char line[160];
            std::snprintf(line, sizeof(line), "resources : %d ファイル (%.1f MB)%s", copied, static_cast<double>(bytes) / 1048576.0,
                settings_.excludeUnused ? (" / 除いた : " + std::to_string(skipped) + " ファイル").c_str() : "");
            Log(line);

            // 文字画像 (フォントの代わり)
            if (settings_.bitmapFonts) {
                if (skippedFonts > 0) Log("フォントファイル : " + std::to_string(skippedFonts) + " 個を書き出しませんでした (文字画像を使う)");
                SetStatus("文字画像を作っています...");
                TextHarvest harvest;
                CollectText(harvest);
                std::string bakeError;
                const auto set = BakeFonts(harvest, bakeError);
                if (!set) { Log("[エラー] 文字画像を作れませんでした : " + bakeError); return false; }
                std::vector<std::string> written;
                if (!UIPlatform::SaveBitmapFontSet(*set, Utf8(out), settings_.bitmapFontLayout, written, bakeError)) {
                    Log("[エラー] 文字画像を書けませんでした : " + bakeError);
                    return false;
                }
                Log("文字画像 : " + std::to_string(set->faces.size()) + " 種類 / " + std::to_string(harvest.chars.size()) + " 文字 / " +
                    std::to_string(written.size()) + " ファイル (" + UIPlatform::kBitmapFontFolder + ")");
            }

            // エンジンの物 (EngineResources : シェーダー・プリミティブ・起動のロゴなど)。プロジェクトではエンジンへのリンクなので、リンクの先を辿って全部
            //   (エディタのアイコン Textures/Editor はゲームでは使わないので入れない)
            {
                int engineFiles = 0;
                const fs::path engineResources = root / "EngineResources";
                for (const fs::path& filePath : ListFilesFollowingLinks(engineResources)) {
                    const std::string rel = Utf8(filePath.lexically_relative(root).generic_u8string());
                    if (Lower(rel).rfind("engineresources/textures/editor/", 0) == 0) continue;
                    if (settings_.bitmapFonts && IsFontFile(rel)) continue;
                    if (!CopyOne(filePath, out / FromUtf8(rel), error)) { Log("[エラー] " + rel + " : " + error); return false; }
                    ++engineFiles;
                }
                if (engineFiles == 0) Log("[注意] EngineResources がありません (シェーダーが無いと起動できません)");
                else Log("EngineResources : " + std::to_string(engineFiles) + " ファイル");
            }

            // 最初に開くシーン : 書き出した ProjectSettings.json だけ変える
            ProjectSettings packaged = ProjectSettings::Get();
            packaged.startScene = settings_.startScene;
            packaged.startScenePath = settings_.startScenePath;
            packaged.windowTitle = settings_.windowTitle;
            if (!packaged.SaveTo(out / FromUtf8(ProjectSettings::kFilePath))) { Log("[エラー] ProjectSettings.json を書けませんでした"); return false; }
            Log("Start Scene : " + (settings_.startScene.empty() ? std::string("(シーンデータの最初の物)") : settings_.startScene));
            Log("ウィンドウのタイトル : " + (settings_.windowTitle.empty() ? WindowTitle() + " (main.cpp のまま)" : settings_.windowTitle));

            // スクリプト (*.as。exe が起動時にコンパイルする)
            const fs::path scripts = root / ScriptEngine::kScriptsDir;
            if (settings_.includeScripts && fs::exists(scripts, ec)) {
                int count = 0;
                for (auto it = fs::recursive_directory_iterator(scripts, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (ec) break;
                    if (!it->is_regular_file(ec) || Lower(Utf8(it->path().extension())) != ScriptEngine::kExtension) continue;
                    const fs::path rel = fs::relative(it->path(), root, ec);
                    if (!CopyOne(it->path(), out / rel, error)) { Log("[エラー] " + Utf8(rel) + " : " + error); return false; }
                    ++count;
                }
                Log("スクリプト : " + std::to_string(count) + " ファイル");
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
        std::vector<std::string> tracedScenes_;     // シーンを辿って調べたときの、通るシーン
        std::filesystem::path lastOutput_;
        char filter_[128] = {};
        int traceChoice_ = 1;                       // ラジオボタン用 (1 = シーンを辿る)
        bool visible_ = false;
        ImVec2 windowMin_{}, windowMax_{};
        std::vector<std::string> dropped_;      // 落とされたファイル (次の Draw で受け取る)
        std::atomic<bool> quietLog_{ false };
        // 文字画像モードで再生 (エディタ)
        bool previewOn_ = false;
        bool previewReady_ = false;             // 作り終わった (次の Draw でエディタに渡す)
        std::shared_ptr<const UIPlatform::BitmapFontSet> pendingPreview_;
        std::string harvestSummary_;            // 最後に集めた結果 (何種類・何文字)
        std::string harvestChars_;              // 最後に集めた文字
        char extraBuffer_[8192] = {};
        bool extraBufferLoaded_ = false;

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
        std::string menuError_;                 // File メニューの「Visual Studio で開く」が失敗したときの理由
        std::atomic<bool> picking_{ false };    // フォルダを選ぶダイアログを開いている
        std::string pickedFolder_;
        bool pickedReady_ = false;
    };

} // namespace EGGEngine

#endif
