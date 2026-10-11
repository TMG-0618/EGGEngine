#pragma once
// ============================================================
// ScriptConsoleWindow : C# の Debug.Log とコンパイル結果を表示するウィンドウ
// ============================================================
#ifdef _DEBUG
#include "EGGEngine/Editor/EditorWindow.h"
#include "EGGEngine/Scripting/ScriptEngine.h"
#include "externals/imgui/imgui.h"

namespace EGGEngine {

    class ScriptConsoleWindow : public EditorWindow {
    public:
        const char* GetName() const override { return "Console"; }

        void Draw() override {
            if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }
            ScriptEngine* scripts = ScriptEngine::GetInstance();

            if (ImGui::Button("Clear")) scripts->ClearLogs();
            ImGui::SameLine();
            if (ImGui::Button("Recompile")) scripts->RequestCompile();
            ImGui::SameLine();
            ImGui::Checkbox("Log", &showLog_);
            ImGui::SameLine();
            ImGui::Checkbox("Warning", &showWarning_);
            ImGui::SameLine();
            ImGui::Checkbox("Error", &showError_);
            ImGui::SameLine();
            ImGui::TextDisabled("| %s", scripts->StatusText().c_str());
            ImGui::Separator();

            ImGui::BeginChild("##ConsoleLog", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_HorizontalScrollbar);
            const auto logs = scripts->GetLogs();
            for (const auto& entry : logs) {
                if ((entry.level == 0 && !showLog_) || (entry.level == 1 && !showWarning_) || (entry.level >= 2 && !showError_)) continue;
                const ImVec4 color = entry.level >= 2 ? ImVec4(1.0f, 0.45f, 0.45f, 1.0f)
                    : entry.level == 1 ? ImVec4(1.0f, 0.85f, 0.35f, 1.0f)
                    : ImVec4(0.9f, 0.9f, 0.9f, 1.0f);
                ImGui::PushStyleColor(ImGuiCol_Text, color);
                ImGui::TextUnformatted(entry.text.c_str());
                ImGui::PopStyleColor();
            }
            // 新しいログが来たら一番下へ
            if (logs.size() != lastCount_) {
                lastCount_ = logs.size();
                ImGui::SetScrollHereY(1.0f);
            }
            ImGui::EndChild();
            ImGui::End();
        }

    private:
        bool showLog_ = true;
        bool showWarning_ = true;
        bool showError_ = true;
        size_t lastCount_ = 0;
    };

} // namespace EGGEngine
#endif
