#pragma once
// ============================================================
// EditorSettingsWindow : メニューバーの「Editor」メニューと、「Editor Settings」ウィンドウ
//   ・自分だけの設定 (UserSettings/ に保存。git には上がらない)
//   ・Theme : エディタの色。クリックするとすぐ切り替わって保存される
// ============================================================
#ifdef EGG_EDITOR

#include "externals/imgui/imgui.h"
#include "EGGEngine/Editor/EditorPreferences.h"
#include "EGGEngine/Editor/EditorTheme.h"

namespace EGGEngine {

    class EditorSettingsWindow {
    public:
        static EditorSettingsWindow* GetInstance() {
            static EditorSettingsWindow instance;
            return &instance;
        }

        // ImGui::BeginMainMenuBar() の中で呼ぶ
        void DrawMenu() {
            if (ImGui::BeginMenu("Editor")) {
                if (ImGui::MenuItem("Editor Settings...")) open_ = true;
                if (ImGui::BeginMenu("Theme")) {
                    DrawThemeItems(false);
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
        }

        // ImGui::EndMainMenuBar() の後(メニューの外)で毎フレーム呼ぶ
        void Draw() {
            if (!open_) return;
            ImGui::SetNextWindowSize(ImVec2(420.0f, 380.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("Editor Settings", &open_)) { ImGui::End(); return; }
            ImGui::TextDisabled("このPCだけの設定です (UserSettings/ に保存。git には上がりません)");
            ImGui::Separator();
            ImGui::TextUnformatted("Theme");
            DrawThemeItems(true);
            ImGui::End();
        }

    private:
        void DrawThemeItems(bool large) {
            EditorPreferences& prefs = EditorPreferences::Get();
            for (const EditorTheme::Info& theme : EditorTheme::List()) {
                ImGui::PushID(theme.id);
                // 色見本 (背景・差し色・薄い色)
                const ImVec2 swatch(large ? 16.0f : 12.0f, large ? 16.0f : 12.0f);
                const ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoDragDrop;
                ImGui::ColorButton("##dark", theme.dark, flags, swatch);   ImGui::SameLine(0.0f, 2.0f);
                ImGui::ColorButton("##accent", theme.accent, flags, swatch); ImGui::SameLine(0.0f, 2.0f);
                ImGui::ColorButton("##light", theme.light, flags, swatch);  ImGui::SameLine();
                const bool selected = prefs.GetTheme() == theme.id;
                const bool clicked = large ? ImGui::Selectable(theme.label, selected) : ImGui::MenuItem(theme.label, nullptr, selected);
                if (clicked && !selected) prefs.SetTheme(EditorTheme::Apply(theme.id));
                ImGui::PopID();
            }
        }

        bool open_ = false;
    };

} // namespace EGGEngine

#endif // EGG_EDITOR
