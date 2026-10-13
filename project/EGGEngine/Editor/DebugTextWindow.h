#pragma once
// ============================================================
// DebugTextWindow : デバッグテキストを表示するウィンドウ (Debug Text)
//   ・DebugLog::Print で書いたテキスト (そのフレームの分だけ)
//   ・DebugLog::Watch で書いた「名前 = 値」の一覧 (最後の値を表示し続ける)
// ============================================================
#ifdef EGG_EDITOR
#include "EGGEngine/DebugLog/DebugLog.h"
#include "EGGEngine/Editor/EditorWindow.h"
#include "externals/imgui/imgui.h"

namespace EGGEngine {

    class DebugTextWindow : public EditorWindow {
    public:
        const char* GetName() const override { return "Debug Text"; }

        void Draw() override {
            if (!ImGui::Begin(GetName(), &isOpen_)) { ImGui::End(); return; }

            // ---- Print (このフレームの分) ----
            const auto texts = DebugLog::GetFrameTexts();
            if (texts.empty()) {
                ImGui::TextDisabled("DebugLog::Print(\"x = {}\", x); で、ここに毎フレームの値を表示できます");
            }
            for (const auto& text : texts) ImGui::TextUnformatted(text.c_str());

            // ---- Watch (名前 = 最後の値) ----
            const auto watches = DebugLog::GetWatches();
            if (!watches.empty()) {
                ImGui::Spacing();
                ImGui::SeparatorText("Watch");
                ImGui::SameLine();
                if (ImGui::SmallButton("Clear")) DebugLog::ClearWatches();

                const uint64_t frame = DebugLog::GetFrame();
                if (ImGui::BeginTable("##Watch", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
                    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 140.0f);
                    ImGui::TableSetupColumn("Value");
                    for (const auto& w : watches) {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(w.label.c_str());
                        ImGui::TableSetColumnIndex(1);
                        // しばらく更新されていない値は暗く出す (今も更新されているかが分かるように)
                        const bool stale = frame > w.frame + 60;
                        if (stale) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                        ImGui::TextUnformatted(w.value.c_str());
                        if (stale) ImGui::PopStyleColor();
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::End();
        }
    };

} // namespace EGGEngine
#endif
