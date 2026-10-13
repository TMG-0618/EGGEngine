#pragma once
// ============================================================
// ScriptConsoleWindow : ログを表示するウィンドウ (Console)
//   C++ の DebugLog::Log / Warning / Error と、C# の Debug.Log、スクリプトのコンパイル結果が
//   すべてここに並ぶ (中身は DebugLog が持っている)
// ============================================================
#ifdef EGG_EDITOR
#include <algorithm>
#include <string>
#include "EGGEngine/DebugLog/DebugLog.h"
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
            const auto entries = DebugLog::GetEntries();

            // 種類ごとの件数 (チェックボックスに出す)
            int counts[3] = { 0, 0, 0 };
            for (const auto& e : entries) ++counts[(std::min)(static_cast<int>(e.level), 2)];

            // ---- ツールバー ----
            if (ImGui::Button("Clear")) DebugLog::Clear();
            ImGui::SameLine();
            if (ImGui::Button("Copy")) CopyToClipboard(entries);
            ImGui::SameLine();
            if (ImGui::Button("Recompile")) scripts->RequestCompile();
            ImGui::SameLine();
            ImGui::Checkbox(("Log (" + std::to_string(counts[0]) + ")###ShowLog").c_str(), &showLog_);
            ImGui::SameLine();
            ImGui::Checkbox(("Warning (" + std::to_string(counts[1]) + ")###ShowWarning").c_str(), &showWarning_);
            ImGui::SameLine();
            ImGui::Checkbox(("Error (" + std::to_string(counts[2]) + ")###ShowError").c_str(), &showError_);
            ImGui::SameLine();
            ImGui::Checkbox("Time", &showTime_);
            ImGui::SameLine();
            ImGui::Checkbox("Auto Scroll", &autoScroll_);

            filter_.Draw("Filter", 200.0f);
            ImGui::SameLine();
            ImGui::TextDisabled("| %s", scripts->StatusText().c_str());
            ImGui::Separator();

            // ---- ログ本体 ----
            ImGui::BeginChild("##ConsoleLog", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_HorizontalScrollbar);
            for (const auto& entry : entries) {
                if (!IsVisible(entry.level)) continue;
                if (!filter_.PassFilter(entry.text.c_str())) continue;

                const ImVec4 color = entry.level == LogLevel::Error ? ImVec4(1.0f, 0.45f, 0.45f, 1.0f)
                    : entry.level == LogLevel::Warning ? ImVec4(1.0f, 0.85f, 0.35f, 1.0f)
                    : ImVec4(0.9f, 0.9f, 0.9f, 1.0f);
                if (showTime_) {
                    ImGui::TextDisabled("%s", entry.time.c_str());
                    ImGui::SameLine();
                }
                ImGui::PushStyleColor(ImGuiCol_Text, color);
                ImGui::TextUnformatted(entry.text.c_str());
                ImGui::PopStyleColor();
            }
            // 新しいログが来たら一番下へ (自分で上にスクロールして読んでいる間は動かさない)
            const uint64_t version = DebugLog::GetVersion();
            if (version != lastVersion_) {
                lastVersion_ = version;
                if (autoScroll_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f) ImGui::SetScrollHereY(1.0f);
            }
            ImGui::EndChild();
            ImGui::End();
        }

    private:
        bool IsVisible(LogLevel level) const {
            switch (level) {
            case LogLevel::Warning: return showWarning_;
            case LogLevel::Error:   return showError_;
            default:                return showLog_;
            }
        }

        // 今表示している条件のログをまとめてクリップボードへ
        void CopyToClipboard(const std::vector<DebugLog::Entry>& entries) const {
            std::string text;
            for (const auto& e : entries) {
                if (!IsVisible(e.level) || !filter_.PassFilter(e.text.c_str())) continue;
                text += e.time;
                text += e.level == LogLevel::Error ? " [Error] " : e.level == LogLevel::Warning ? " [Warning] " : " ";
                text += e.text;
                text += "\n";
            }
            ImGui::SetClipboardText(text.c_str());
        }

        bool showLog_ = true;
        bool showWarning_ = true;
        bool showError_ = true;
        bool showTime_ = true;
        bool autoScroll_ = true;
        ImGuiTextFilter filter_;
        uint64_t lastVersion_ = 0;
    };

} // namespace EGGEngine
#endif
