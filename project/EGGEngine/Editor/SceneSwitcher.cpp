#include "EGGEngine/Editor/SceneSwitcher.h"
#include "EGGEngine/Audio/Audio.h"

#ifdef EGG_EDITOR
#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/SceneEditor.h"
#endif

namespace EGGEngine {

#if defined(EGG_EDITOR)
    SceneSwitcher* SceneSwitcher::GetInstance() {
        static SceneSwitcher instance;
        return &instance;
    }
#endif

#if defined(EGG_EDITOR)
    void SceneSwitcher::SetScenes(std::vector<SceneInfo> scenes, std::function<void(SceneID, const std::string&)> requestChange) {
        scenes_ = std::move(scenes);
        requestChange_ = std::move(requestChange);
    }
#endif

#if defined(EGG_EDITOR)
    void SceneSwitcher::SetCurrent(SceneID id, const std::string& dataScenePath) {
        current_ = id;
        currentPath_ = dataScenePath;
        // ゲーム中からの切り替えだった場合: 新しいシーンをそのまま Play 状態にする
        // (この時点で新しいシーンの Initialize は終わっていて、SceneEditor にシーンが渡されている)
        if (resumePlay_) {
            resumePlay_ = false;
            SceneEditor::GetInstance()->Play();
        }
    }
#endif

#if defined(EGG_EDITOR)
    void SceneSwitcher::DrawMenu() {
        // Scene : このプロジェクトのシーン (resources の *.scene.json) を選んで切り替える。
        //   保存していない変更があれば、切り替える前に聞く (DrawPopup)
        if (ImGui::BeginMenu("Scene")) {
            for (const auto& s : scenes_) {
                const bool isCurrent = (s.id == current_);
                if (ImGui::MenuItem(s.name.c_str(), nullptr, isCurrent) && !isCurrent) {
                    Request(s.id, std::string());
                }
            }
            // データシーン(Project ウィンドウの「+」→ Scene で作ったもの)
            const std::vector<SceneManager::DataSceneInfo> dataScenes = SceneManager::GetDataScenes(ImGui::IsWindowAppearing());
            if (!scenes_.empty() && !dataScenes.empty()) ImGui::Separator();
            for (const auto& s : dataScenes) {
                const bool isCurrent = (current_ == SceneID::Data && s.path == currentPath_);
                ImGui::PushID(s.path.c_str());
                if (ImGui::MenuItem(s.name.c_str(), nullptr, isCurrent) && !isCurrent) {
                    Request(SceneID::Data, s.path);
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.path.c_str());
                ImGui::PopID();
            }
            if (scenes_.empty() && dataScenes.empty()) {
                ImGui::TextDisabled("このプロジェクトにシーンがありません");
                ImGui::TextDisabled("(Project ウィンドウの「+」→ Scene で作れます)");
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Reload Current Scene")) Request(current_, currentPath_);
            ImGui::EndMenu();
        }
        ImGui::TextDisabled("  Scene: %s", NameOf(current_, currentPath_).c_str());
    }
#endif

#if defined(EGG_EDITOR)
    void SceneSwitcher::DrawPopup() {
        if (openPopup_) {
            ImGui::OpenPopup(kPopupName);
            openPopup_ = false;
        }

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(kPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("現在のシーンに未保存の変更があります。");
            ImGui::Text("切り替え先: %s", NameOf(pending_, pendingPath_).c_str());
            ImGui::Separator();

            if (ImGui::Button("保存して切り替え")) {
                SceneEditor::GetInstance()->Save();
                Commit();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("破棄して切り替え")) {
                Commit();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("キャンセル")) {
                resumePlay_ = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
#endif

#if defined(EGG_EDITOR)
    void SceneSwitcher::Request(SceneID id, const std::string& dataScenePath, bool keepPlaying) {
        pending_ = id;
        pendingPath_ = dataScenePath;
        resumePlay_ = keepPlaying && SceneEditor::GetInstance()->IsPlaying();
        // Play 中なら編集状態に戻してから判断する(Play 中の動いた後の状態を「変更」と誤認しないため)
        // (この後シーンを切り替えるので、Stop でのシーンの作り直しはしない)
        SceneEditor::GetInstance()->Stop(false);
        // Play を続けずに切り替えるなら、シーンを切り替えても続ける音も止める
        if (!resumePlay_) Audio::GetInstance()->StopAllSounds();

        if (SceneEditor::GetInstance()->HasUnsavedChanges()) {
            openPopup_ = true;        // 確認ダイアログへ(メニューの外で開く)
        } else {
            Commit();
        }
    }
#endif

#if defined(EGG_EDITOR)
    std::string SceneSwitcher::NameOf(SceneID id, const std::string& dataScenePath) const {
        if (id == SceneID::Data) return SceneManager::DataSceneName(dataScenePath);
        for (const auto& s : scenes_) {
            if (s.id == id) return s.name;
        }
        return "?";
    }
#endif

#if defined(EGG_EDITOR)
    void SceneSwitcher::KeepPlayingAfterSwitch() { resumePlay_ = SceneEditor::GetInstance()->IsPlaying(); }
#endif

} // namespace EGGEngine
