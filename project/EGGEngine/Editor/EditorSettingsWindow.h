#pragma once
// ============================================================
// EditorSettingsWindow : メニューバーの「Editor」メニューと、「Editor Settings」ウィンドウ
//   ・自分だけの設定 (UserSettings/ に保存。git には上がらない)
//   ・Font : エディタの文字 (Sharp / Clean / Classic)。次に起動したときから
//   ・Theme : エディタの色。クリックするとすぐ切り替わって保存される
//   ・Custom : 背景・暗い色・差し色・薄い色の 4 色をカラーエディタで決める自分だけのテーマ。
//              色を変えるとすぐ反映され、手を離したときに保存される。ほかのテーマの色をコピーして作り始めることもできる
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
            ImGui::SetNextWindowSize(ImVec2(440.0f, 520.0f), ImGuiCond_FirstUseEver);
            if (!ImGui::Begin("Editor Settings", &open_)) { ImGui::End(); return; }
            ImGui::TextDisabled("このPCだけの設定です (UserSettings/ に保存。git には上がりません)");
            ImGui::Separator();
            DrawFontItems();
            ImGui::Separator();
            ImGui::TextUnformatted("Theme");
            DrawThemeItems(true);
            ImGui::Separator();
            ImGui::TextUnformatted("Custom の色");
            DrawCustomEditor(true);
            ImGui::End();
        }

    private:
        using Colors = EditorTheme::Colors;

        static ImVec4 ToVec(const EditorPreferences::Rgb& c) { return ImVec4(c.r, c.g, c.b, 1.0f); }
        static EditorPreferences::Rgb ToRgb(const ImVec4& v) { return { v.x, v.y, v.z }; }

        static Colors CustomColors() {
            const EditorPreferences::CustomColors& c = EditorPreferences::Get().GetCustomColors();
            return Colors{ ToVec(c.background), ToVec(c.dark), ToVec(c.accent), ToVec(c.light) };
        }
        static void StoreCustom(const Colors& colors, bool save) {
            EditorPreferences::Get().SetCustomColors(
                { ToRgb(colors.background), ToRgb(colors.dark), ToRgb(colors.accent), ToRgb(colors.light) }, save);
        }
        static void UseCustom() {
            EditorPreferences& prefs = EditorPreferences::Get();
            if (prefs.GetTheme() != EditorTheme::kCustomId) prefs.SetTheme(EditorTheme::kCustomId);
            EditorTheme::ApplyPreferences();
        }

        // 色見本 : 背景・暗い色・差し色・薄い色
        static void Swatches(const Colors& colors, bool large) {
            const ImVec2 size(large ? 16.0f : 12.0f, large ? 16.0f : 12.0f);
            const ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoDragDrop;
            ImGui::ColorButton("##background", colors.background, flags, size); ImGui::SameLine(0.0f, 2.0f);
            ImGui::ColorButton("##dark", colors.dark, flags, size);             ImGui::SameLine(0.0f, 2.0f);
            ImGui::ColorButton("##accent", colors.accent, flags, size);         ImGui::SameLine(0.0f, 2.0f);
            ImGui::ColorButton("##light", colors.light, flags, size);           ImGui::SameLine();
        }

        void DrawThemeItems(bool large) {
            EditorPreferences& prefs = EditorPreferences::Get();
            for (const EditorTheme::Info& theme : EditorTheme::List()) {
                ImGui::PushID(theme.id);
                Swatches(theme.colors, large);
                const bool selected = prefs.GetTheme() == theme.id;
                const bool clicked = large ? ImGui::Selectable(theme.label, selected) : ImGui::MenuItem(theme.label, nullptr, selected);
                if (clicked && !selected) prefs.SetTheme(EditorTheme::Apply(theme.id));
                ImGui::PopID();
            }
            // ---- Custom ----
            ImGui::Separator();
            ImGui::PushID("Custom");
            Swatches(CustomColors(), large);
            const bool selected = prefs.GetTheme() == EditorTheme::kCustomId;
            const char* label = "Custom (カスタム)";
            const bool clicked = large ? ImGui::Selectable(label, selected) : ImGui::MenuItem(label, nullptr, selected);
            if (clicked && !selected) UseCustom();
            ImGui::PopID();
            // メニューでは、Custom を選んでいるときだけその場で色を変えられるようにする
            if (!large && prefs.GetTheme() == EditorTheme::kCustomId) {
                ImGui::Indent();
                DrawCustomEditor(false);
                ImGui::Unindent();
            }
        }

        // カスタムの 4 色のカラーエディタ。動かしている間はすぐ反映し、手を離したら保存する
        void DrawCustomEditor(bool large) {
            Colors colors = CustomColors();
            const ImGuiColorEditFlags flags = large ? ImGuiColorEditFlags_DisplayRGB : ImGuiColorEditFlags_NoInputs;
            struct Row { const char* label; ImVec4* color; const char* help; };
            const Row rows[] = {
                { "背景##custom", &colors.background, "ウィンドウ・入力欄の黒" },
                { "暗い色##custom", &colors.dark, "選択中のタイトルバー・タブ・枠線などの、色みのある黒" },
                { "差し色##custom", &colors.accent, "ボタン・選択。乗せたとき / 押したときの色は、差し色と薄い色の間から自動で作る" },
                { "薄い色##custom", &colors.light, "チェックマーク・スライダーのつまみなど、目立たせたい所" },
            };
            for (const Row& row : rows) {
                float rgb[3] = { row.color->x, row.color->y, row.color->z };
                if (ImGui::ColorEdit3(row.label, rgb, flags)) {
                    *row.color = ImVec4(rgb[0], rgb[1], rgb[2], 1.0f);
                    StoreCustom(colors, false);
                    UseCustom();
                    customDirty_ = true;
                }
                if (large && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", row.help);
            }
            // 動かし終わったら (マウスを離したら) ファイルに保存する。動かしている間は毎フレーム書かない
            if (customDirty_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                EditorPreferences::Get().Save();
                customDirty_ = false;
            }
            if (!large) return;

            // ほかのテーマの色をコピーして、作り始める
            ImGui::Spacing();
            ImGui::TextDisabled("テーマの色をコピー");
            if (ImGui::BeginCombo("##copyFrom", "コピー元を選ぶ")) {
                for (const EditorTheme::Info& theme : EditorTheme::List()) {
                    ImGui::PushID(theme.id);
                    Swatches(theme.colors, false);
                    if (ImGui::Selectable(theme.label)) {
                        StoreCustom(theme.colors, true);
                        UseCustom();
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }

        // 文字 : 起動するときに読むので、変えたら次に起動したときから
        void DrawFontItems() {
            EditorPreferences& prefs = EditorPreferences::Get();
            if (startFont_.empty()) startFont_ = prefs.GetFont();      // 今のエディタが使っている物
            ImGui::TextUnformatted("Font");
            struct Item { const char* id; const char* label; const char* help; };
            const Item items[] = {
                { EditorPreferences::kFontSharp, "Sharp (Bahnschrift + Meiryo UI)", "角ばった英数字。EGGEngine のロゴの字に近い" },
                { EditorPreferences::kFontClean, "Clean (Segoe UI + Meiryo UI)", "Windows の標準の字" },
                { EditorPreferences::kFontClassic, "Classic (MS ゴシック)", "前の見た目" },
            };
            for (const Item& item : items) {
                if (ImGui::RadioButton(item.label, prefs.GetFont() == item.id)) prefs.SetFont(item.id);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", item.help);
            }
            if (prefs.GetFont() != startFont_) ImGui::TextColored(EditorTheme::LightColor(), "エディタを開き直すと変わります");
        }

        bool open_ = false;
        std::string startFont_;         // 起動したときの文字 (変えたら「開き直すと変わる」と出す)
        bool customDirty_ = false;      // カスタムの色を変えたが、まだ保存していない
    };

} // namespace EGGEngine

#endif // EGG_EDITOR
