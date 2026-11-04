#pragma once
// ============================================================
// ExternalChangeDialog : エディタの外で、開いているシーンのファイルが書き換わったときの確認
//
//   Visual Studio / GitHub Desktop でブランチを切り替えた・Pull した後、エディタに戻ってきた (ウィンドウが前に来た) ときに、
//   開いているシーンのファイル (*.scene.json) の更新時刻を、開いた・保存したときの時刻 (SceneEditor::GetKnownFileTime) と比べる。
//   違っていたら「外で変更がありました」と出して、反映する (シーンを読み直す) か、今の状態のままにするかを選ぶ。
//     ・保存していない変更があるときは、反映すると消えることも出す
//     ・Play 中なら止めてから読み直す
//     ・ファイルが無くなった (そのブランチには無いシーン) ときは、そのことだけ出す
//   ブランチ (.git/HEAD) が変わっていたら、それも一緒に出す
//   スクリプト (.as)・マテリアルグラフは、もともとファイルが変わると自分で読み直す
//
//   Draw : ImGui を組み立てている間に、毎フレーム呼ぶ (Editor::DrawMenuBar)
// ============================================================
#ifdef EGG_EDITOR

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <Windows.h>

#include "externals/imgui/imgui.h"
#include "EGGEngine/Core/ProjectPaths.h"
#include "EGGEngine/Editor/SceneEditor.h"
#include "EGGEngine/Editor/SceneSwitcher.h"
#include "EGGEngine/WindowApp/WindowApp.h"

namespace EGGEngine {

    class ExternalChangeDialog {
    public:
        static ExternalChangeDialog* GetInstance() {
            static ExternalChangeDialog instance;
            return &instance;
        }

        // 今すぐ調べる (ウィンドウが前に来たときに自分で呼ぶ。メニューなどから呼んでもよい)
        void Check() {
            SceneEditor* editor = SceneEditor::GetInstance();
            const std::string branch = CurrentBranch();
            if (branch_.empty()) branch_ = branch;
            const std::string& path = editor->GetSavePath();
            if (path.empty()) { branch_ = branch; return; }

            std::error_code ec;
            const bool exists = std::filesystem::exists(path, ec);
            if (!exists) {
                if (missingPath_ == path) return;           // もう知らせた
                missingPath_ = path;
                Open(Kind::Missing, path, branch);
                return;
            }
            missingPath_.clear();
            const auto time = std::filesystem::last_write_time(path, ec);
            if (ec || time == editor->GetKnownFileTime()) { branch_ = branch; return; }
            Open(Kind::Changed, path, branch);
        }

        void Draw() {
            // エディタのウィンドウが前に来た瞬間に調べる (ほかのアプリから戻ってきたとき)
            const bool focused = GetForegroundWindow() == WindowApp::GetInstance()->GetHwnd();
            if (focused && !wasFocused_) checkRequested_ = true;
            wasFocused_ = focused;
            // ほかの確認 (保存していない変更など) が出ている間は待つ
            const bool otherPopup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
            if (checkRequested_ && !otherPopup && !visible_) {
                checkRequested_ = false;
                Check();
            }

            static constexpr const char* kPopup = "外で変更がありました###externalChange";
            if (openRequested_ && !otherPopup) {
                ImGui::OpenPopup(kPopup);
                openRequested_ = false;
            }
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

            SceneEditor* editor = SceneEditor::GetInstance();
            if (!branchFrom_.empty() && branchFrom_ != branchTo_) {
                ImGui::Text("ブランチが変わりました : %s → %s", branchFrom_.c_str(), branchTo_.c_str());
                ImGui::Spacing();
            }
            if (kind_ == Kind::Missing) {
                ImGui::Text("開いているシーンのファイルが無くなりました。");
                ImGui::TextDisabled("%s", path_.c_str());
                ImGui::TextWrapped("今のブランチには無いシーンかもしれません。Scene メニューから、別のシーンを開いてください。\n"
                                   "(このまま保存すると、今のエディタの中身でファイルを作り直します)");
                ImGui::Separator();
                if (ImGui::Button("OK", ImVec2(120.0f, 0.0f))) Close();
                ImGui::EndPopup();
                return;
            }

            ImGui::Text("開いているシーンのファイルが、エディタの外で書き換わりました。");
            ImGui::TextDisabled("%s", path_.c_str());
            ImGui::TextDisabled("(git の Pull・ブランチの切り替えなど)");
            const bool unsaved = editor->HasUnsavedEdits();
            if (unsaved) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.3f, 1.0f), "保存していない変更があります。反映すると、その変更は消えます。");
            }
            if (editor->IsPlaying()) ImGui::TextDisabled("(Play を止めてから読み直します)");
            ImGui::Separator();
            if (ImGui::Button(unsaved ? "反映する (自分の変更を捨てる)" : "反映する (読み直す)")) {
                if (editor->IsPlaying()) editor->Stop(false);
                SceneSwitcher::GetInstance()->ReloadCurrent();  // ファイルから作り直す (SetScene で時刻を覚え直す)
                Close();
            }
            ImGui::SameLine();
            if (ImGui::Button("反映しない (今のまま)")) {
                // 次に保存すると、外の変更をエディタの中身で上書きする (もう聞かない)
                editor->RememberFileTime();
                Close();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("エディタの中身はそのまま。次に保存すると、外の変更は上書きされます");
            ImGui::EndPopup();
        }

    private:
        enum class Kind { Changed, Missing };
        ExternalChangeDialog() = default;

        void Open(Kind kind, const std::string& path, const std::string& branch) {
            kind_ = kind;
            path_ = path;
            branchFrom_ = branch_;
            branchTo_ = branch;
            branch_ = branch;
            openRequested_ = true;
            visible_ = true;
        }
        void Close() {
            ImGui::CloseCurrentPopup();
            visible_ = false;
        }

        // 今のブランチの名前 (プロジェクトの .git/HEAD。git でなければ空)
        static std::string CurrentBranch() {
            std::ifstream file(ProjectPaths::ProjectRoot() / ".git" / "HEAD");
            std::string line;
            if (!file || !std::getline(file, line)) return std::string();
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
            static constexpr const char* kRef = "ref: refs/heads/";
            if (line.rfind(kRef, 0) == 0) return line.substr(std::char_traits<char>::length(kRef));
            return line.size() > 7 ? line.substr(0, 7) : line;     // ブランチではなく Commit を開いている
        }

        bool wasFocused_ = true;
        bool checkRequested_ = false;
        bool openRequested_ = false;
        bool visible_ = false;
        Kind kind_ = Kind::Changed;
        std::string path_;
        std::string missingPath_;
        std::string branch_;
        std::string branchFrom_, branchTo_;
    };

} // namespace EGGEngine

#endif
