#ifdef EGG_EDITOR
#include "SceneTransitionEditorWindow.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "externals/imgui/imgui.h"
#include "EGGEngine/SceneManager/SceneManager.h"
#include "EGGEngine/UI/UIPlatform.h"

namespace EGGEngine {

    namespace {
        // 文字列の一覧から 1 つ選ぶコンボ。変わったら true
        bool ComboString(const char* label, std::string& value, const std::vector<std::string>& options) {
            bool changed = false;
            if (ImGui::BeginCombo(label, value.c_str())) {
                for (const auto& option : options) {
                    const bool selected = option == value;
                    if (ImGui::Selectable(option.c_str(), selected)) { value = option; changed = true; }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            return changed;
        }

        const char* PhaseLabel(SceneTransition::Phase phase) {
            switch (phase) {
            case SceneTransition::Phase::Out: return "Out (hiding)";
            case SceneTransition::Phase::Hold: return "Hold (scene switches here)";
            case SceneTransition::Phase::In: return "In (showing)";
            default: return "-";
            }
        }
    }

    std::string SceneTransitionEditorWindow::CleanName(const std::string& name) {
        std::string out;
        for (const char c : name) {
            if (std::string("\\/:*?\"<>|. ").find(c) == std::string::npos) out += c;
        }
        return out;
    }

    std::string SceneTransitionEditorWindow::UniqueName(const std::string& base) {
        const auto names = SceneTransition::GetNames(true);
        std::string name = base;
        for (int n = 1; std::find(names.begin(), names.end(), name) != names.end(); ++n) {
            char suffix[16];
            std::snprintf(suffix, sizeof(suffix), "%d", n);
            name = base + suffix;
        }
        return name;
    }

    void SceneTransitionEditorWindow::Select(const std::string& name) {
        TransitionData loaded;
        if (!SceneTransition::Load(name, loaded)) return;
        selected_ = name;
        data_ = loaded;
        dirty_ = false;
        history_.Reset();
        std::snprintf(renameBuffer_, sizeof(renameBuffer_), "%s", name.c_str());
        Restart();
    }

    namespace {
        // 元に戻すで比べる用 : 設定を文字にする
        std::string TransitionKey(const TransitionData& d) {
            char text[512];
            std::snprintf(text, sizeof(text), "%s|%g,%g,%g,%g|%g,%g,%g|%d|%g|%g,%g|",
                d.type.c_str(), d.color.x, d.color.y, d.color.z, d.color.w, d.outTime, d.holdTime, d.inTime,
                d.count, d.stagger, d.centerX, d.centerY);
            return std::string(text) + d.image + "|" + d.direction + "|" + d.easing + "|" + d.inMode;
        }
    }

    void SceneTransitionEditorWindow::UndoRedo(bool redo) {
        const std::string name = data_.name;
        const bool applied = redo ? history_.Redo(data_, TransitionKey) : history_.Undo(data_, TransitionKey);
        if (!applied) return;
        data_.name = name;
        dirty_ = true;      // 下で保存する
        Restart();
    }

    void SceneTransitionEditorWindow::Restart() {
        auto* transition = SceneTransition::Get();
        if (previewMode_ == PreviewMode::Playing) transition->Preview(data_, loop_, playOnly_);
        else if (previewMode_ == PreviewMode::Frozen) {
            transition->ShowFrozen(data_, scrubPhase_ == 0 ? SceneTransition::Phase::Out : SceneTransition::Phase::In, scrub_);
        }
    }

    void SceneTransitionEditorWindow::Draw() {
        if (!ImGui::Begin(GetName(), &isOpen_)) {
            ImGui::End();
            return;
        }
        if (!initialized_) {
            initialized_ = true;
            SceneTransition::CreateDefaultsIfEmpty();
            const auto names = SceneTransition::GetNames(true);
            if (!names.empty()) Select(names.front());
        }
        // ウィンドウを閉じたら、プレビューも止める
        if (!isOpen_ && previewMode_ != PreviewMode::None) {
            SceneTransition::Get()->Stop();
            previewMode_ = PreviewMode::None;
        }

        ImGui::BeginChild("##TransitionList", ImVec2(170.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
        DrawList();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##TransitionDetail", ImVec2(0.0f, 0.0f));
        if (selected_.empty()) {
            ImGui::TextDisabled("Create a transition with \"+ New\".");
        } else {
            DrawPreview();
            ImGui::SeparatorText("Settings");
            if (DrawProperties()) {
                dirty_ = true;
                Restart();
            }
            ImGui::SeparatorText("Use it");
            DrawUsage();
        }
        ImGui::EndChild();

        // 元に戻す / やり直す (このウィンドウを選んでいて、文字を打っていないとき)
        if (!selected_.empty()) {
            ImGuiIO& io = ImGui::GetIO();
            if (io.KeyCtrl && !io.WantTextInput && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) UndoRedo(io.KeyShift);
                else if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) UndoRedo(true);
            }
            history_.Track(data_, TransitionKey, EditHistoryInput::PointerBusy());
        }

        // 編集し終わったら(ドラッグ中でなければ)保存する
        if (dirty_ && !ImGui::IsAnyItemActive()) {
            SceneTransition::Save(data_);
            dirty_ = false;
        }
        ImGui::End();
    }

    void SceneTransitionEditorWindow::DrawList() {
        if (ImGui::Button("+ New")) {
            TransitionData d;
            d.name = UniqueName("NewTransition");
            SceneTransition::Save(d);
            Select(d.name);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(selected_.empty());
        if (ImGui::Button("Copy")) {
            TransitionData d = data_;
            d.name = UniqueName(selected_ + "Copy");
            SceneTransition::Save(d);
            Select(d.name);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete")) ImGui::OpenPopup("DeleteTransition");
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("DeleteTransition")) {
            ImGui::Text("Delete \"%s\"?", selected_.c_str());
            ImGui::TextDisabled("Buttons that use it will switch without a transition.");
            if (ImGui::Button("Delete")) {
                std::error_code ec;
                std::filesystem::remove(SceneTransition::PathOf(selected_), ec);
                SceneTransition::Get()->Stop();
                previewMode_ = PreviewMode::None;
                selected_.clear();
                const auto names = SceneTransition::GetNames(true);
                if (!names.empty()) Select(names.front());
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::Separator();
        for (const auto& name : SceneTransition::GetNames()) {
            if (ImGui::Selectable(name.c_str(), name == selected_)) {
                if (dirty_) { SceneTransition::Save(data_); dirty_ = false; }
                Select(name);
            }
        }
    }

    void SceneTransitionEditorWindow::DrawPreview() {
        auto* transition = SceneTransition::Get();
        // 本当のシーン切り替え中はプレビューしない
        const bool switching = transition->IsSwitching();
        if (previewMode_ == PreviewMode::Playing && !transition->IsPlaying()) previewMode_ = PreviewMode::None;

        ImGui::SeparatorText("Preview (shown on the Game View)");
        ImGui::BeginDisabled(switching);
        auto play = [&](SceneTransition::Phase only) {
            playOnly_ = only;
            previewMode_ = PreviewMode::Playing;
            transition->Preview(data_, loop_, only);
        };
        if (ImGui::Button("Play")) play(SceneTransition::Phase::Idle);
        ImGui::SameLine();
        if (ImGui::Button("Out only")) play(SceneTransition::Phase::Out);
        ImGui::SameLine();
        if (ImGui::Button("In only")) play(SceneTransition::Phase::In);
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            transition->Stop();
            previewMode_ = PreviewMode::None;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Loop", &loop_) && previewMode_ == PreviewMode::Playing) play(playOnly_);

        // 止めた絵で確かめる(スクラブ)
        ImGui::RadioButton("Out", &scrubPhase_, 0);
        ImGui::SameLine();
        ImGui::RadioButton("In", &scrubPhase_, 1);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool scrubbed = ImGui::SliderFloat("##Scrub", &scrub_, 0.0f, 1.0f, "frame %.2f");
        if (scrubbed || (ImGui::IsItemActive() && previewMode_ != PreviewMode::Frozen)) {
            previewMode_ = PreviewMode::Frozen;
            Restart();
        }
        ImGui::EndDisabled();

        if (switching) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Switching scenes: %s", PhaseLabel(transition->GetPhase()));
        } else if (previewMode_ == PreviewMode::Playing) {
            char label[64];
            std::snprintf(label, sizeof(label), "%s", PhaseLabel(transition->GetPhase()));
            ImGui::ProgressBar(transition->GetPhaseProgress(), ImVec2(-FLT_MIN, 0.0f), label);
        } else if (previewMode_ == PreviewMode::Frozen) {
            ImGui::TextDisabled("Showing a still frame. Press Stop to hide it.");
        } else {
            ImGui::TextDisabled("Total %.2f s (out %.2f + hold %.2f + in %.2f)",
                data_.outTime + data_.holdTime + data_.inTime, data_.outTime, data_.holdTime, data_.inTime);
        }
    }

    bool SceneTransitionEditorWindow::DrawProperties() {
        bool changed = false;

        // 名前(ファイル名)
        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputText("##Rename", renameBuffer_, sizeof(renameBuffer_));
        ImGui::SameLine();
        const std::string newName = CleanName(renameBuffer_);
        ImGui::BeginDisabled(newName.empty() || newName == selected_);
        if (ImGui::Button("Rename")) {
            const auto names = SceneTransition::GetNames(true);
            if (std::find(names.begin(), names.end(), newName) == names.end()) {
                std::error_code ec;
                std::filesystem::rename(SceneTransition::PathOf(selected_), SceneTransition::PathOf(newName), ec);
                if (!ec) { SceneTransition::GetNames(true); Select(newName); }
            }
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Buttons / code that use the old name need to be updated.");
        }

        changed |= ComboString("Type", data_.type, TransitionData::Types());
        changed |= ImGui::ColorEdit4("Color", &data_.color.x);
        if (data_.UsesImage()) {
            char image[260];
            std::snprintf(image, sizeof(image), "%s", data_.image.c_str());
            if (ImGui::InputTextWithHint("Image", "resources/....png (empty = color only)", image, sizeof(image))) {
                data_.image = image;
                changed = true;
            }
            // Project ウィンドウから画像をドロップしても入れられるようにする
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH")) {
                    data_.image.assign(static_cast<const char*>(payload->Data), payload->DataSize > 0 ? payload->DataSize - 1 : 0);
                    changed = true;
                }
                ImGui::EndDragDropTarget();
            }
        }

        changed |= ImGui::DragFloat("Out time", &data_.outTime, 0.01f, 0.0f, 10.0f, "%.2f s");
        changed |= ImGui::DragFloat("Hold time", &data_.holdTime, 0.01f, 0.0f, 10.0f, "%.2f s");
        changed |= ImGui::DragFloat("In time", &data_.inTime, 0.01f, 0.0f, 10.0f, "%.2f s");
        changed |= ComboString("Easing", data_.easing, TransitionData::Easings());

        if (data_.UsesDirection()) {
            changed |= ComboString("Direction", data_.direction, TransitionData::Directions());
        }
        if (data_.type == "Wipe" || data_.type == "Blinds" || data_.type == "Diamonds") {
            changed |= ComboString("In mode", data_.inMode, TransitionData::InModes());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Continue: keeps moving the same way when opening\nReverse: goes back the way it came");
        }
        if (data_.UsesCount()) {
            changed |= ImGui::SliderInt(data_.type == "Blinds" ? "Strips" : "Columns", &data_.count, 1, data_.type == "Blinds" ? 60 : 40);
            changed |= ImGui::SliderFloat("Stagger", &data_.stagger, 0.0f, 0.95f, "%.2f");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("0 = all at once, larger = one after another");
        }
        if (data_.UsesCenter()) {
            changed |= ImGui::SliderFloat("Center X", &data_.centerX, 0.0f, 1.0f, "%.2f");
            changed |= ImGui::SliderFloat("Center Y", &data_.centerY, 0.0f, 1.0f, "%.2f");
        }
        data_.outTime = (std::max)(data_.outTime, 0.0f);
        data_.holdTime = (std::max)(data_.holdTime, 0.0f);
        data_.inTime = (std::max)(data_.inTime, 0.0f);
        return changed;
    }

    void SceneTransitionEditorWindow::DrawUsage() {
        ImGui::TextWrapped("UI button: onClick = ChangeScene (or Restart), transition = %s", selected_.c_str());
        const std::string code = "SceneManager::GetInstance()->RequestChangeByName(\"Game\", \"" + selected_ + "\");";
        ImGui::TextDisabled("%s", code.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy code")) ImGui::SetClipboardText(code.c_str());

        // 実際に切り替えて試す
        const std::vector<std::string> scenes = UIPlatform::GetSceneNames();
        if (scenes.empty()) return;
        testScene_ = (std::clamp)(testScene_, 0, static_cast<int>(scenes.size()) - 1);
        ImGui::SetNextItemWidth(160.0f);
        if (ImGui::BeginCombo("##TestScene", scenes[testScene_].c_str())) {
            for (int i = 0; i < static_cast<int>(scenes.size()); ++i) {
                if (ImGui::Selectable(scenes[i].c_str(), i == testScene_)) testScene_ = i;
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(SceneTransition::Get()->IsSwitching());
        if (ImGui::Button("Switch to this scene with it")) {
            if (dirty_) { SceneTransition::Save(data_); dirty_ = false; }
            SceneTransition::Get()->Stop();
            previewMode_ = PreviewMode::None;
            SceneManager::GetInstance()->RequestChangeByName(scenes[testScene_], selected_);
        }
        ImGui::EndDisabled();
    }

} // namespace EGGEngine
#endif
