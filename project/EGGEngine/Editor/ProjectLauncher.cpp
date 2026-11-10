#ifdef EGG_EDITOR
#include "ProjectLauncher.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <ShObjIdl.h>
#include <shellapi.h>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Core/ProjectSettings.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/ImGuiManager/ImGuiManager.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/Editor/EditorPreferences.h"
#include "EGGEngine/Editor/EditorTheme.h"
#include "EGGEngine/SceneData/SceneData.h"
#include "EGGEngine/Component/Component.h"
#include "EGGEngine/Component/PropertyVisitor.h"
#include "EGGEngine/Model/PrimitiveMesh.h"
#include "EGGEngine/Core/EGGEngine.h"
#include "EGGEngine/Editor/LauncherPreview.h"

namespace fs = std::filesystem;

namespace EGGEngine::ProjectLauncher {

    namespace {

        using ProjectPaths::ToUtf8;
        using ProjectPaths::FromUtf8;

        // ============================================================
        // フォルダを選ぶダイアログ (別のスレッドで開く。結果は次のフレームで受け取る)
        // ============================================================
        std::atomic<bool> g_picking{ false };
        std::mutex g_pickMutex;
        std::wstring g_picked;
        bool g_pickedReady = false;
        int g_pickPurpose = 0;      // 1 = 既存を開く、2 = 新しいプロジェクトの場所

        void StartPickFolder(int purpose, const wchar_t* title) {
            if (g_picking.exchange(true)) return;
            g_pickPurpose = purpose;
            const std::wstring caption = title;
            std::thread([caption] {
                std::wstring picked;
                if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
                    IFileOpenDialog* dialog = nullptr;
                    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
                        DWORD options = 0;
                        dialog->GetOptions(&options);
                        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
                        dialog->SetTitle(caption.c_str());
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
                    std::lock_guard<std::mutex> lock(g_pickMutex);
                    g_picked = picked;
                    g_pickedReady = !picked.empty();
                }
                g_picking = false;
            }).detach();
        }

        bool TakePicked(fs::path& out, int& purpose) {
            std::lock_guard<std::mutex> lock(g_pickMutex);
            if (!g_pickedReady) return false;
            g_pickedReady = false;
            out = g_picked;
            purpose = g_pickPurpose;
            return true;
        }

        // ============================================================
        // 新しいプロジェクトの中身
        // ============================================================
        bool WriteText(const fs::path& path, const std::string& text) {
            std::error_code ec;
            fs::create_directories(path.parent_path(), ec);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << text;
            return static_cast<bool>(out);
        }

        const char* kGitIgnore =
            "# ============================================================\r\n"
            "# EGGEngine のプロジェクト\r\n"
            "#   共有する物 : Assets / resources (下の物を除く) / EGGProject.json / ProjectSettings\r\n"
            "#   エンジン (EGGEngine.exe) は各自が持ち、このフォルダをランチャーの「既存のプロジェクトを開く」で開く\r\n"
            "# ============================================================\r\n"
            "\r\n"
            "# 各自の PC で作られる物\r\n"
            "Library/\r\n"
            "UserSettings/\r\n"
            "logs/\r\n"
            "Dumps/\r\n"
            "SaveData/\r\n"
            "imgui.ini\r\n"
            "\r\n"
            "# エンジンの物 (EngineResources) へのリンク (開いたときにエンジンが作る。各自のエンジンを指す)\r\n"
            "/EngineResources\r\n"
            "# 前の版のリンク (今の版は開いたときに外す)\r\n"
            "resources/Shader\r\n"
            "resources/engine\r\n"
            "resources/EditorResources\r\n"
            "resources/primitives\r\n"
            "\r\n"
            "# スクリプトの自動生成 (開いたときにエンジンが作る)\r\n"
            "Assets/Scripts/as.predefined\r\n"
            "Assets/Scripts/EGGEngine/\r\n"
            "Assets/Scripts/.vscode/\r\n"
            "\r\n"
            "# Visual Studio / VSCode が作る物 (開いている間はロックされていて、git に入れられない)\r\n"
            ".vs/\r\n"
            ".vscode/\r\n"
            "*.user\r\n"
            "*.suo\r\n"
            "\r\n"
            "# パッケージ化の出力 (exe・zip。大きいので上げない)\r\n"
            "Package/\r\n";

        // 前の版のエンジンで作ったプロジェクトの .gitignore に、足りない行を足す (開くたびに調べる。.gitignore が無ければ何もしない)
        //   /EngineResources : 開くとエンジンの物へのジャンクションができる。git に無視させないと、GitHub Desktop などに
        //   エンジンのシェーダー・画像が「新しいファイル」として並び、そこで「変更を破棄」するとジャンクションの先
        //   (エンジンの本物のフォルダ) の中身が消える。なので必ず足す
        void EnsureGitIgnore(const fs::path& folder) {
            const fs::path path = folder / ".gitignore";
            std::error_code ec;
            if (!fs::is_regular_file(path, ec)) return;
            std::ifstream in(path, std::ios::binary);
            std::string current((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            in.close();
            std::vector<std::string> lines;
            {
                std::string line;
                for (char c : current) {
                    if (c == '\n') { if (!line.empty() && line.back() == '\r') line.pop_back(); lines.push_back(line); line.clear(); }
                    else line.push_back(c);
                }
                if (!line.empty()) lines.push_back(line);
            }
            std::string missing;
            static const char* const kRequired[] = { "/EngineResources", "Assets/Scripts/.vscode/", ".vs/", ".vscode/", "*.user", "*.suo", "Package/" };
            for (const char* required : kRequired) {
                if (std::find(lines.begin(), lines.end(), std::string(required)) == lines.end()) missing += std::string(required) + "\r\n";
            }
            if (missing.empty()) return;
            std::ofstream out(path, std::ios::binary | std::ios::app);
            if (!out) return;
            if (!current.empty() && current.back() != '\n') out << "\r\n";
            out << "\r\n# エンジンが足した物 (エンジンの物へのリンク・Visual Studio / VSCode が作る物・パッケージ化の出力)\r\n" << missing;
        }

        ComponentData MakeComponent(const char* type, const nlohmann::json& overrides) {
            ComponentData cd;
            cd.type = type;
            if (auto comp = ComponentRegistry::Get().Create(type)) {
                JsonWriteVisitor writer;
                comp->Reflect(writer);
                cd.params = writer.Result();
            }
            for (auto it = overrides.begin(); it != overrides.end(); ++it) cd.params[it.key()] = it.value();
            return cd;
        }

        std::string BoxPath(float r, float g, float b) {
            PrimitiveMesh::Spec spec = PrimitiveMesh::MakeDefault("Box");
            spec.material.color[0] = r;
            spec.material.color[1] = g;
            spec.material.color[2] = b;
            spec.material.color[3] = 1.0f;
            return PrimitiveMesh::ToPath(spec);
        }

        // 市松模様 (2 x 2 マス) のテクスチャ。エンジンの primitives (プロジェクトにはリンクでつながる) にある
        constexpr const char* kCheckerTexture = "EngineResources/Primitives/Checker.png";

        // DemoScene : スカイボックス・真上から真下へのライト・真ん中の Cube・-Z の斜め上から見るカメラ・市松模様の DemoField
        bool WriteDemoSceneFile(const std::string& path) {
            SceneData scene;
            scene.lighting.enabled = true;
            scene.lighting.direction = Vector3(0.0f, -1.0f, 0.0f);
            scene.lighting.intensity = 1.0f;
            scene.environment.background = "Skybox";

            // DemoField : 1 つのオブジェクト (50 x 2 x 50 の Box)。上の面が y = 0。
            //   市松模様はテクスチャ (EngineResources/Primitives/Checker.png = 2 x 2 マス) を 5 x 5 回くり返して 10 x 10 マス (1 マス 5m) にする
            //   (前はマスを 64 個のオブジェクトにしていたが、ほかのコンポーネントからオブジェクトを選ぶときに邪魔なので 1 つにした)
            constexpr int kTiles = 10;
            constexpr float kTile = 5.0f;
            constexpr float kThickness = 2.0f;
            PrimitiveMesh::Spec field = PrimitiveMesh::MakeDefault("Box");
            field.values["width"] = kTile * kTiles;
            field.values["height"] = kThickness;
            field.values["depth"] = kTile * kTiles;
            field.material.texture = kCheckerTexture;
            field.material.uvScale[0] = kTiles * 0.5f;
            field.material.uvScale[1] = kTiles * 0.5f;
            const uint32_t fieldId = scene.AddNamed("DemoField", PrimitiveMesh::ToPath(field), Vector3(0.0f, -kThickness * 0.5f, 0.0f));
            if (SceneObjectData* o = scene.Find(fieldId)) {
                ColliderData c;
                c.type = "AABB";
                c.center = Vector3(0.0f, 0.0f, 0.0f);
                c.size = Vector3(kTile * kTiles, kThickness, kTile * kTiles);
                o->colliders.push_back(c);
            }

            // 真ん中の Cube (何も付けていない)
            scene.AddNamed("Cube", BoxPath(1.0f, 1.0f, 1.0f), Vector3(0.0f, 0.5f, 0.0f));

            // カメラ : -Z の斜め上から真ん中を見る
            const uint32_t camera = scene.AddNamed("Main Camera", "", Vector3(0.0f, 6.0f, -10.0f));
            if (SceneObjectData* o = scene.Find(camera)) {
                o->SetEulerDegrees(Vector3(31.0f, 0.0f, 0.0f));
                o->components.push_back(MakeComponent("CameraComponent", nlohmann::json{ { "cameraIndex", 0 }, { "isStarting", true } }));
            }
            return scene.SaveToFile(path);
        }

        bool CopyFolder(const fs::path& from, const fs::path& to) {
            std::error_code ec;
            if (!fs::is_directory(from, ec)) return true;
            fs::create_directories(to, ec);
            fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
            return !ec;
        }

        // ============================================================
        // 画面
        // ============================================================
        enum class Page { Projects, New };

        struct State {
            Page page = Page::Projects;
            std::vector<ProjectPaths::RecentProject> recent;
            char search[128] = "";
            char newName[128] = "My Project";
            char newLocation[512] = "";
            std::string message;
            bool messageIsError = false;
            int selected = -1;
            int hovered = -1;           // カーソルを合わせている行 (このフレーム)
            bool done = false;
            // プレビューの画像 (プロジェクトのフォルダごと)
            std::map<fs::path, std::unique_ptr<LauncherPreview::PreviewImage>> previews;
        };

        std::string FormatTime(long long seconds) {
            if (seconds <= 0) return "-";
            std::time_t t = static_cast<std::time_t>(seconds);
            std::tm tm{};
            localtime_s(&tm, &t);
            char buf[32];
            std::strftime(buf, sizeof(buf), "%Y/%m/%d %H:%M", &tm);
            return buf;
        }

        void Refresh(State& s) {
            s.recent = ProjectPaths::LoadRecent();
            // 初めて起動したとき : エンジンのフォルダ自身も、プロジェクトとして並べる
            //   (配布したエディタのフォルダはプロジェクトではないので並べない : EGGProject.json がある所だけ)
            std::error_code ec;
            if (s.recent.empty() && std::filesystem::exists(ProjectPaths::EngineRoot() / ProjectPaths::kProjectFile, ec)) {
                ProjectPaths::RecentProject p;
                p.path = ProjectPaths::EngineRoot();
                p.name = ProjectPaths::ReadProjectName(p.path);
                s.recent.push_back(p);
                ProjectPaths::SaveRecent(s.recent);
            }
        }

        void OpenProject(State& s, const fs::path& folder) {
            if (!ProjectPaths::LooksLikeProject(folder)) {
                s.message = ToUtf8(folder) + " はプロジェクトのフォルダではありません (EGGProject.json / resources / Assets がありません)";
                s.messageIsError = true;
                return;
            }
            std::string error;
            if (!ProjectPaths::Open(folder, error)) {
                s.message = "開けませんでした : " + error;
                s.messageIsError = true;
                return;
            }
            s.done = true;
        }

        const ImVec4 kAccent(1.0f, 0.62f, 0.2f, 1.0f);

        void DrawHeader() {
            ImGui::SetWindowFontScale(2.2f);
            ImGui::TextColored(kAccent, "EGGEngine");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::SameLine();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 14.0f);
            ImGui::TextDisabled("Launcher  /  Engine %s", ProjectPaths::kEngineVersion);
            ImGui::Separator();
        }

        // カーソルを合わせているプロジェクト (無ければ選んでいる物) のプレビュー
        //   画像 : Project Settings の Preview Image、無ければ Library/LauncherPreview.png
        //          (Start Scene を Play したときの最初の画面。エディタが自動で撮る)
        void DrawPreview(State& s, float width, float height) {
            ImGui::BeginChild("##preview", ImVec2(width, height), ImGuiChildFlags_Borders);
            const int index = s.hovered >= 0 ? s.hovered : s.selected;
            if (index < 0 || index >= static_cast<int>(s.recent.size())) {
                ImGui::TextDisabled("プロジェクトにカーソルを合わせると、");
                ImGui::TextDisabled("ここに画面が出ます");
                ImGui::EndChild();
                return;
            }
            const auto& p = s.recent[index];
            auto& slot = s.previews[p.path];
            if (!slot) slot = std::make_unique<LauncherPreview::PreviewImage>();
            const fs::path file = LauncherPreview::FindPreviewFile(p.path);
            const ImTextureID texture = slot->Get(file);

            const float inner = ImGui::GetContentRegionAvail().x;
            if (texture) {
                ImGui::Image(texture, ImVec2(inner, inner / (std::max)(0.1f, slot->Aspect())));
            } else {
                // 画像が無いとき : 同じ大きさの枠
                const ImVec2 start = ImGui::GetCursorScreenPos();
                const ImVec2 size(inner, inner * 9.0f / 16.0f);
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->AddRectFilled(start, ImVec2(start.x + size.x, start.y + size.y), IM_COL32(30, 30, 36, 255), 4.0f);
                const char* text = "プレビューはまだありません";
                const ImVec2 textSize = ImGui::CalcTextSize(text);
                draw->AddText(ImVec2(start.x + (size.x - textSize.x) * 0.5f, start.y + (size.y - textSize.y) * 0.5f), IM_COL32(140, 140, 150, 255), text);
                ImGui::Dummy(size);
            }
            ImGui::Spacing();
            ImGui::SetWindowFontScale(1.3f);
            ImGui::TextWrapped("%s", p.name.c_str());
            ImGui::SetWindowFontScale(1.15f);
            ImGui::TextDisabled("最後に開いた日 : %s", FormatTime(p.lastOpened).c_str());
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", ToUtf8(p.path).c_str());
            ImGui::PopTextWrapPos();
            if (!texture) {
                ImGui::Spacing();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextDisabled("開いて Start Scene を Play すると、ゲーム用カメラの最初の画面が撮られます。"
                    "Project Settings の Launcher / Icon で画像を選ぶこともできます。");
                ImGui::PopTextWrapPos();
            }
            ImGui::EndChild();
        }

        void DrawProjects(State& s) {
            if (ImGui::Button("新規作成", ImVec2(160.0f, 40.0f))) {
                s.page = Page::New;
                s.message.clear();
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(g_picking.load());
            if (ImGui::Button("既存のプロジェクトを開く…", ImVec2(240.0f, 40.0f))) StartPickFolder(1, L"開くプロジェクトのフォルダ");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8.0f);
            ImGui::InputTextWithHint("##search", "検索", s.search, sizeof(s.search));
            ImGui::Spacing();

            const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX;
            const float bottom = s.message.empty() ? 0.0f : ImGui::GetTextLineHeightWithSpacing() * 2.0f;
            // 右にプレビュー (ウィンドウが狭いときは小さく)
            const float avail = ImGui::GetContentRegionAvail().x;
            const float previewWidth = (std::max)(220.0f, (std::min)(420.0f, avail * 0.34f));
            const float tableHeight = (std::max)(120.0f, ImGui::GetContentRegionAvail().y - bottom);
            int hoveredNow = -1;
            if (ImGui::BeginTable("##projects", 3, flags, ImVec2(avail - previewWidth - ImGui::GetStyle().ItemSpacing.x, tableHeight))) {
                ImGui::TableSetupColumn("プロジェクト", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("最後に開いた日", ImGuiTableColumnFlags_WidthFixed, 170.0f);
                ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableHeadersRow();
                int removeIndex = -1;
                for (int i = 0; i < static_cast<int>(s.recent.size()); ++i) {
                    const auto& p = s.recent[i];
                    const std::string pathText = ToUtf8(p.path);
                    if (s.search[0] != '\0' && p.name.find(s.search) == std::string::npos && pathText.find(s.search) == std::string::npos) continue;
                    std::error_code ec;
                    const bool exists = fs::is_directory(p.path, ec);
                    ImGui::PushID(i);
                    ImGui::TableNextRow(ImGuiTableRowFlags_None, 52.0f);
                    ImGui::TableSetColumnIndex(0);
                    const ImVec2 start = ImGui::GetCursorPos();
                    if (ImGui::Selectable("##row", s.selected == i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick |
                        ImGuiSelectableFlags_AllowOverlap, ImVec2(0.0f, 46.0f))) {
                        s.selected = i;
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && exists) OpenProject(s, p.path);
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem)) hoveredNow = i;
                    ImGui::SetCursorPos(ImVec2(start.x + 6.0f, start.y + 4.0f));
                    ImGui::SetWindowFontScale(1.25f);
                    ImGui::TextColored(exists ? ImVec4(1, 1, 1, 1) : ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", p.name.c_str());
                    ImGui::SetWindowFontScale(1.0f);
                    ImGui::SetCursorPosX(start.x + 6.0f);
                    if (exists) ImGui::TextDisabled("%s", pathText.c_str());
                    else ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "見つかりません : %s", pathText.c_str());
                    ImGui::TableSetColumnIndex(1);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 14.0f);
                    ImGui::TextUnformatted(FormatTime(p.lastOpened).c_str());
                    ImGui::TableSetColumnIndex(2);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10.0f);
                    ImGui::BeginDisabled(!exists);
                    if (ImGui::Button("開く", ImVec2(70.0f, 28.0f))) OpenProject(s, p.path);
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::Button("外す", ImVec2(60.0f, 28.0f))) removeIndex = i;
                    ImGui::SetItemTooltip("一覧から外す (フォルダは消えません)");
                    ImGui::PopID();
                    if (s.done) break;
                }
                ImGui::EndTable();
                if (removeIndex >= 0) {
                    ProjectPaths::RemoveRecent(s.recent[removeIndex].path);
                    s.recent.erase(s.recent.begin() + removeIndex);
                    s.selected = -1;
                    hoveredNow = -1;
                }
            }
            s.hovered = hoveredNow;
            ImGui::SameLine();
            DrawPreview(s, previewWidth, tableHeight);
        }

        void DrawNew(State& s) {
            ImGui::SetWindowFontScale(1.4f);
            ImGui::TextUnformatted("新しいプロジェクト");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::Spacing();

            // テンプレート (今は 1 つ)
            ImGui::BeginChild("##template", ImVec2(320.0f, 150.0f), ImGuiChildFlags_Borders);
            ImGui::TextColored(kAccent, "3D (DemoScene)");
            ImGui::Spacing();
            ImGui::TextWrapped("市松模様の DemoField・真ん中の Cube・-Z の斜め上から見るカメラ・スカイボックス・真上からのライト。"
                "Kit のスクリプト (Assets/Scripts/Kit) 入り");
            ImGui::EndChild();
            ImGui::Spacing();

            ImGui::TextUnformatted("プロジェクト名");
            ImGui::SetNextItemWidth(480.0f);
            ImGui::InputText("##name", s.newName, sizeof(s.newName));
            ImGui::TextUnformatted("場所");
            ImGui::SetNextItemWidth(480.0f);
            ImGui::InputText("##location", s.newLocation, sizeof(s.newLocation));
            ImGui::SameLine();
            ImGui::BeginDisabled(g_picking.load());
            if (ImGui::Button("…##pickLocation")) StartPickFolder(2, L"新しいプロジェクトを作る場所");
            ImGui::EndDisabled();
            const fs::path folder = FromUtf8(s.newLocation) / FromUtf8(s.newName);
            ImGui::TextDisabled("作るフォルダ : %s", ToUtf8(folder).c_str());
            ImGui::Spacing();

            if (ImGui::Button("作成", ImVec2(160.0f, 40.0f))) {
                std::string error;
                if (CreateProject(s.newName, FromUtf8(s.newLocation), error)) {
                    s.done = true;
                } else {
                    s.message = "作れませんでした : " + error;
                    s.messageIsError = true;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("戻る", ImVec2(120.0f, 40.0f))) {
                s.page = Page::Projects;
                s.message.clear();
            }
        }

        void DrawLauncher(State& s) {
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->WorkPos);
            ImGui::SetNextWindowSize(viewport->WorkSize);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28.0f, 20.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
            const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBringToFrontOnFocus;
            if (ImGui::Begin("##EGGLauncher", nullptr, flags)) {
                ImGui::SetWindowFontScale(1.0f);
                DrawHeader();
                ImGui::Spacing();
                ImGui::SetWindowFontScale(1.15f);
                if (s.page == Page::Projects) DrawProjects(s);
                else DrawNew(s);
                if (!s.message.empty()) {
                    ImGui::TextColored(s.messageIsError ? ImVec4(1.0f, 0.45f, 0.45f, 1.0f) : ImVec4(0.6f, 1.0f, 0.6f, 1.0f), "%s", s.message.c_str());
                }
            }
            ImGui::End();
            ImGui::PopStyleVar(2);

            // フォルダを選んだ結果
            fs::path picked;
            int purpose = 0;
            if (TakePicked(picked, purpose)) {
                if (purpose == 1) OpenProject(s, picked);
                else if (purpose == 2) {
                    const std::string text = ToUtf8(picked);
                    strncpy_s(s.newLocation, text.c_str(), _TRUNCATE);
                }
            }
        }

        std::wstring Widen(const std::string& utf8) {
            if (utf8.empty()) return std::wstring();
            const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>((std::max)(length, 0)), L'\0');
            if (length > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), length);
            return out;
        }

    } // namespace

    bool WriteDemoScene(const std::string& path) { return WriteDemoSceneFile(path); }

    fs::path ProjectFromCommandLine() {
        int count = 0;
        LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &count);
        fs::path result;
        if (args) {
            for (int i = 1; i + 1 < count; ++i) {
                if (_wcsicmp(args[i], L"-project") == 0 || _wcsicmp(args[i], L"--project") == 0) result = args[i + 1];
            }
            LocalFree(args);
        }
        return result;
    }

    bool CreateProject(const std::string& name, const fs::path& location, std::string& error) {
        if (name.empty()) { error = "プロジェクト名を入れてください"; return false; }
        for (const char c : std::string("\\/:*?\"<>|")) {
            if (name.find(c) != std::string::npos) { error = "名前に \\ / : * ? \" < > | は使えません"; return false; }
        }
        if (location.empty()) { error = "場所を入れてください"; return false; }
        const fs::path folder = location / FromUtf8(name);
        std::error_code ec;
        if (fs::exists(folder, ec) && !fs::is_empty(folder, ec)) { error = ToUtf8(folder) + " はもうあります (空ではありません)"; return false; }
        fs::create_directories(folder, ec);
        if (ec) { error = ToUtf8(folder) + " を作れませんでした"; return false; }

        const fs::path engine = ProjectPaths::EngineRoot();
        for (const char* dir : { "Assets/Scripts", "resources/scenes", "resources/ProjectSettings", "resources/ai", "resources/models", "resources/textures", "resources/sounds" }) {
            fs::create_directories(folder / dir, ec);
        }
        CopyFolder(engine / "Assets" / "Scripts" / "Kit", folder / "Assets" / "Scripts" / "Kit");
        CopyFolder(engine / "resources" / "transitions", folder / "resources" / "transitions");
        CopyFolder(engine / "resources" / "posteffects", folder / "resources" / "posteffects");   // ポストエフェクトのプリセット (グレースケール・ぼかしなど)
        WriteText(folder / ".gitignore", kGitIgnore);
        nlohmann::json project;
        project["name"] = name;
        project["engineVersion"] = ProjectPaths::kEngineVersion;
        WriteText(folder / ProjectPaths::kProjectFile, project.dump(4) + "\n");

        // ここからはプロジェクトのフォルダの中で作る (相対パスで書く)
        if (!ProjectPaths::Open(folder, error)) return false;
        const std::string scenePath = "resources/scenes/DemoScene.scene.json";
        if (!WriteDemoSceneFile(scenePath)) { error = "DemoScene を書けませんでした"; return false; }
        ProjectSettings settings;
        settings.startScene = "DemoScene";
        settings.startScenePath = scenePath;
        settings.useStartSceneInEditor = true;
        if (!settings.SaveTo(ProjectSettings::kFilePath)) { error = "ProjectSettings を書けませんでした"; return false; }
        return true;
    }

    bool Run() {
        State state;
        Refresh(state);
        strncpy_s(state.newLocation, ToUtf8(ProjectPaths::DefaultProjectsFolder()).c_str(), _TRUNCATE);
        SetWindowTextW(WindowApp::GetInstance()->GetHwnd(), L"EGGEngine - Launcher");
        ShowWindow(WindowApp::GetInstance()->GetHwnd(), SW_SHOW);

        Renderer* renderer = Renderer::GetInstance();
        ImGuiManager* imgui = ImGuiManager::GetInstance();
        while (!state.done) {
            WindowApp* window = WindowApp::GetInstance();
            if (window->ProcessMessage()) return false;
            // ウィンドウの大きさが変わったら、描画先も作り直す (EGGEngine::Update と同じ。最小化中の 0 x 0 は無視)
            if (window->IsResized()) {
                const int32_t width = window->GetWidth();
                const int32_t height = window->GetHeight();
                if (width > 0 && height > 0) {
                    DirectXCommon::GetInstance()->Resize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
                    EGGEngine::GetRenderTexture().Resize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
                }
                window->ResetResized();
            }
            renderer->BeginFrame();
            renderer->EndFrame();
            imgui->NewFrame();
            DrawLauncher(state);
            imgui->Render();
            renderer->Present();
        }
        // プレビューの画像を返す (ここから先は、プロジェクトのテクスチャを読む)
        for (auto& [path, image] : state.previews) if (image) image->Release();
        state.previews.clear();
        return true;
    }

    void OnProjectOpened() {
        // .gitignore に足りない行 (.vs/ など) があれば足す
        EnsureGitIgnore(ProjectPaths::ProjectRoot());
        // プロジェクトの設定を読み直す (ランチャーの間はエンジンのフォルダの物だった)
        ProjectSettings::Get() = ProjectSettings::Load();
        EditorPreferences::EnsureDirectory();
        EditorPreferences::Get().Load();
        EditorTheme::ApplyPreferences();
        ImGuiIO& io = ImGui::GetIO();
        std::error_code ec;
        if (io.IniFilename && fs::exists(io.IniFilename, ec)) ImGui::LoadIniSettingsFromDisk(io.IniFilename);
        const std::wstring title = L"EGGEngine - " + Widen(ProjectPaths::ProjectName());
        SetWindowTextW(WindowApp::GetInstance()->GetHwnd(), title.c_str());
    }

    void RelaunchToLauncher() {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const fs::path engine = ProjectPaths::EngineRoot();
        std::wstring command = L"\"" + std::wstring(exe) + L"\"";
        std::vector<wchar_t> buffer(command.begin(), command.end());
        buffer.push_back(L'\0');
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe, buffer.data(), nullptr, nullptr, FALSE, 0, nullptr, engine.c_str(), &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            EGGEngine::RequestQuit();
        }
    }

} // namespace EGGEngine::ProjectLauncher

#endif
