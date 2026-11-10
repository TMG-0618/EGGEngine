#include "EGGEngine/Editor/EditorTheme.h"

#include <algorithm>

#include "EGGEngine/Editor/EditorPreferences.h"

#ifdef EGG_EDITOR

namespace EGGEngine {
namespace EditorTheme {

    namespace {

        // ============================================================
        // テーマの表
        //   tint   : 背景の黒・枠線などに混ぜる色み (1 = その色を強く、全部 1 なら白黒)
        //   accent : 差し色 (ボタンの基本色)
        //   hover  : マウスを乗せたとき
        //   active : 押している間・選択中
        //   light  : 薄い差し色 (チェックマーク・スライダーのつまみなど、目立たせたい所)
        //   imguiDefault : true なら ImGui 標準の色 (StyleColorsDark) のまま
        // ============================================================
        struct Palette {
            const char* id;
            const char* label;
            ImVec4 tint, accent, hover, active, light;
            bool imguiDefault;
            ImVec4 background = ImVec4(0.01f, 0.01f, 0.01f, 1.0f);    // 背景の黒
            float darkScale = 1.0f;                                    // 色みのある黒の明るさ
        };

        ImVec4 C(float r, float g, float b) { return ImVec4(r, g, b, 1.0f); }

        const std::vector<Palette>& Palettes() {
            static const std::vector<Palette> palettes = {
                //  id          label                    tint                       accent                     hover                      active                     light
                // Chrome : EGGEngine のロゴと同じ、少し青みのあるガンメタルの黒 + 銀色 (初期値)
                { "Chrome",   "Chrome (クローム)",  C(0.82f, 0.90f, 1.00f), C(0.24f, 0.27f, 0.31f), C(0.33f, 0.37f, 0.42f), C(0.45f, 0.50f, 0.56f), C(0.88f, 0.92f, 0.97f), false, C(0.030f, 0.033f, 0.038f), 1.15f },
                { "Dawn",     "Dawn (暁)",          C(1.00f, 0.42f, 0.42f), C(0.55f, 0.20f, 0.20f), C(0.65f, 0.30f, 0.30f), C(0.78f, 0.36f, 0.36f), C(0.95f, 0.52f, 0.52f), false },
                { "Forest",   "Forest (森)",        C(0.40f, 1.00f, 0.50f), C(0.16f, 0.45f, 0.24f), C(0.22f, 0.56f, 0.31f), C(0.28f, 0.68f, 0.38f), C(0.50f, 0.92f, 0.60f), false },
                { "Abyss",    "Abyss (深海)",       C(0.40f, 0.55f, 1.00f), C(0.16f, 0.32f, 0.62f), C(0.22f, 0.42f, 0.74f), C(0.30f, 0.52f, 0.86f), C(0.52f, 0.72f, 1.00f), false },
                { "Twilight", "Twilight (宵)",      C(0.70f, 0.42f, 1.00f), C(0.40f, 0.20f, 0.62f), C(0.50f, 0.28f, 0.74f), C(0.60f, 0.36f, 0.86f), C(0.80f, 0.60f, 1.00f), false },
                { "Sumi",     "Sumi (墨)",          C(1.00f, 1.00f, 1.00f), C(0.36f, 0.36f, 0.36f), C(0.48f, 0.48f, 0.48f), C(0.62f, 0.62f, 0.62f), C(0.92f, 0.92f, 0.92f), false },
                { "Ember",    "Ember (残り火)",     C(1.00f, 0.62f, 0.30f), C(0.66f, 0.34f, 0.10f), C(0.78f, 0.43f, 0.16f), C(0.90f, 0.52f, 0.20f), C(1.00f, 0.72f, 0.38f), false },
                { "Sakura",   "Sakura (桜)",        C(1.00f, 0.50f, 0.75f), C(0.62f, 0.26f, 0.45f), C(0.74f, 0.34f, 0.55f), C(0.86f, 0.42f, 0.64f), C(1.00f, 0.66f, 0.84f), false },
                { "Glacier",  "Glacier (氷)",       C(0.45f, 0.90f, 1.00f), C(0.12f, 0.45f, 0.52f), C(0.18f, 0.56f, 0.64f), C(0.24f, 0.68f, 0.76f), C(0.55f, 0.92f, 1.00f), false },
                { "Gold",     "Gold (金)",          C(1.00f, 0.85f, 0.35f), C(0.58f, 0.46f, 0.12f), C(0.70f, 0.56f, 0.18f), C(0.82f, 0.66f, 0.24f), C(1.00f, 0.86f, 0.45f), false },
                { "ImGuiDark","ImGui 標準",         C(1.00f, 1.00f, 1.00f), C(0.26f, 0.59f, 0.98f), C(0.26f, 0.59f, 0.98f), C(0.06f, 0.53f, 0.98f), C(0.26f, 0.59f, 0.98f), true },
            };
            return palettes;
        }

        const Palette& FindPalette(const std::string& id) {
            for (const Palette& p : Palettes()) if (id == p.id) return p;
            return Palettes().front();
        }

        ImVec4 Gray(float level, float a = 1.0f) { return ImVec4(level, level, level, a); }
        float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
        // 色みのある黒 : level の明るさに tint を掛ける
        ImVec4 Tinted(const Palette& p, float level, float a = 1.0f) {
            const float l = level * p.darkScale;
            return ImVec4(Clamp01(l * p.tint.x), Clamp01(l * p.tint.y), Clamp01(l * p.tint.z), a);
        }
        // 背景の色を少し明るくした色
        ImVec4 Lift(const ImVec4& background, float amount, float a = 1.0f) {
            return ImVec4(Clamp01(background.x + amount), Clamp01(background.y + amount), Clamp01(background.z + amount), a);
        }
        // グレーと色みのある黒の間 (amount = 0 でグレー、1 で Tinted)
        ImVec4 Toned(const Palette& p, float level, float amount, float a = 1.0f) {
            const ImVec4 t = Tinted(p, level);
            return ImVec4(level + (t.x - level) * amount, level + (t.y - level) * amount, level + (t.z - level) * amount, a);
        }
        ImVec4 Mix(const ImVec4& x, const ImVec4& y, float t, float a = 1.0f) {
            return ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, a);
        }
        ImVec4 Alpha(ImVec4 v, float a) { v.w = a; return v; }

        // カスタムの 4 色から、テーマの形 (Palette) を作る
        //   暗い色 → 色み (tint) と明るさ (darkScale)。組み込みのテーマの「暗い色」は Tinted(0.10) なので、行き来しても同じになる
        Palette FromColors(const Colors& colors) {
            Palette p{ kCustomId, "Custom (カスタム)", {}, colors.accent, {}, {}, colors.light, false };
            const ImVec4& d = colors.dark;
            const float peak = (std::max)({ d.x, d.y, d.z });
            if (peak < 0.005f) {
                p.tint = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
                p.darkScale = 0.3f;
            } else {
                p.tint = ImVec4(d.x / peak, d.y / peak, d.z / peak, 1.0f);
                p.darkScale = (std::clamp)(peak / 0.10f, 0.2f, 4.0f);
            }
            p.hover = Mix(colors.accent, colors.light, 0.25f);
            p.active = Mix(colors.accent, colors.light, 0.55f);
            p.background = ImVec4(colors.background.x, colors.background.y, colors.background.z, 1.0f);
            return p;
        }

        Colors ToColors(const Palette& p) {
            if (p.imguiDefault) return Colors{ Gray(0.06f), Gray(0.16f), p.accent, p.light };
            return Colors{ p.background, Tinted(p, 0.10f), p.accent, p.light };
        }

        // 形 : ロゴに合わせたシャープな見た目 (角は丸めない・細い枠線)
        void ApplyShape(ImGuiStyle& style) {
            style.WindowRounding = 0.0f;       // 角は丸めない
            style.ChildRounding = 0.0f;
            style.FrameRounding = 0.0f;
            style.PopupRounding = 0.0f;
            style.ScrollbarRounding = 0.0f;
            style.GrabRounding = 0.0f;
            style.TabRounding = 0.0f;
            style.WindowBorderSize = 1.0f;     // 1px の細い枠線
            style.ChildBorderSize = 1.0f;
            style.PopupBorderSize = 1.0f;
            style.FrameBorderSize = 1.0f;      // 入力欄・ボタンにも枠線 (輪郭がはっきりする)
            style.TabBorderSize = 0.0f;
            style.TabBarBorderSize = 1.0f;
            style.TabBarOverlineSize = 2.0f;   // 選んでいるタブの上の線 (薄い色)
            style.WindowPadding = ImVec2(8.0f, 7.0f);
            style.FramePadding = ImVec2(6.0f, 3.0f);
            style.ItemSpacing = ImVec2(7.0f, 4.0f);
            style.ItemInnerSpacing = ImVec2(5.0f, 4.0f);
            style.ScrollbarSize = 11.0f;
            style.GrabMinSize = 9.0f;
            style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
            style.SeparatorTextBorderSize = 1.0f;
            style.SeparatorTextPadding = ImVec2(10.0f, 3.0f);
            style.DockingSeparatorSize = 1.0f;
        }

        ImVec4 gLight = ImVec4(0.88f, 0.92f, 0.97f, 1.0f);    // 今のテーマの薄い色 (LightColor)
        ImVec4 gRuleDark = ImVec4(0.10f, 0.11f, 0.13f, 1.0f); // 線の両端の暗い色

    } // namespace

    const std::vector<Info>& List() {
        static const std::vector<Info> list = [] {
            std::vector<Info> v;
            for (const Palette& p : Palettes()) v.push_back({ p.id, p.label, ToColors(p) });
            return v;
        }();
        return list;
    }

    Colors ColorsOf(const std::string& id) {
        return ToColors(FindPalette(id));
    }

    std::string Apply(const std::string& id, const Colors* custom) {
        const Palette p = (id == kCustomId && custom) ? FromColors(*custom) : FindPalette(id);
        ImGuiStyle& style = ImGui::GetStyle();
        ImGui::StyleColorsDark(&style);
        ApplyShape(style);
        gLight = p.light;
        gRuleDark = p.imguiDefault ? Gray(0.20f) : Tinted(p, 0.18f);
        if (p.imguiDefault) return p.id;

        ImVec4* c = style.Colors;
        const ImVec4 black = p.background;               // いちばん暗い背景
        const ImVec4 blackSoft = Lift(black, 0.02f);     // 入力欄など、少しだけ明るい黒
        const ImVec4 slider = Mix(p.active, p.light, 0.2f);

        // ---- 文字 ----
        c[ImGuiCol_Text]                  = Gray(0.95f);
        c[ImGuiCol_TextDisabled]          = Toned(p, 0.45f, 0.25f);
        c[ImGuiCol_TextLink]              = p.light;
        c[ImGuiCol_TextSelectedBg]        = Alpha(p.active, 0.45f);
        c[ImGuiCol_InputTextCursor]       = Gray(0.95f);
        // ---- 背景・枠 (元がグレーだった所 → 黒に近い色) ----
        c[ImGuiCol_WindowBg]              = black;
        c[ImGuiCol_ChildBg]               = Alpha(black, 0.0f);
        c[ImGuiCol_PopupBg]               = Alpha(blackSoft, 0.97f);
        c[ImGuiCol_Border]                = Toned(p, 0.20f, 0.7f, 0.85f);     // 細い枠線 (少し明るい、色みのある灰色)
        c[ImGuiCol_BorderShadow]          = Gray(0.0f, 0.0f);
        c[ImGuiCol_MenuBarBg]             = Lift(black, 0.015f);
        c[ImGuiCol_ModalWindowDimBg]      = Gray(0.0f, 0.60f);
        c[ImGuiCol_DockingEmptyBg]        = ImVec4(black.x * 0.5f, black.y * 0.5f, black.z * 0.5f, 1.0f);
        // ---- タイトルバー ----
        c[ImGuiCol_TitleBg]               = Lift(black, 0.005f);
        c[ImGuiCol_TitleBgActive]         = Tinted(p, 0.10f);
        c[ImGuiCol_TitleBgCollapsed]      = Alpha(black, 0.75f);
        // ---- 入力欄・スライダー・チェック ----
        c[ImGuiCol_FrameBg]               = blackSoft;
        c[ImGuiCol_FrameBgHovered]        = Tinted(p, 0.12f);
        c[ImGuiCol_FrameBgActive]         = Tinted(p, 0.22f);
        c[ImGuiCol_CheckMark]             = p.light;
        c[ImGuiCol_CheckboxSelectedBg]    = Tinted(p, 0.35f);
        c[ImGuiCol_SliderGrab]            = slider;
        c[ImGuiCol_SliderGrabActive]      = p.light;
        // ---- ボタン (元が青だった所 → 差し色) ----
        c[ImGuiCol_Button]                = p.accent;
        c[ImGuiCol_ButtonHovered]         = p.hover;
        c[ImGuiCol_ButtonActive]          = p.active;
        // ---- 選択 (ヒエラルキー・折りたたみ見出し・メニュー) ----
        c[ImGuiCol_Header]                = Alpha(p.accent, 0.45f);
        c[ImGuiCol_HeaderHovered]         = Alpha(p.hover, 0.80f);
        c[ImGuiCol_HeaderActive]          = p.active;
        // ---- 区切り線・サイズ変更のつまみ ----
        c[ImGuiCol_Separator]             = Toned(p, 0.18f, 0.6f);
        c[ImGuiCol_SeparatorHovered]      = Alpha(p.hover, 0.78f);
        c[ImGuiCol_SeparatorActive]       = p.active;
        c[ImGuiCol_ResizeGrip]            = Alpha(p.accent, 0.20f);
        c[ImGuiCol_ResizeGripHovered]     = Alpha(p.hover, 0.67f);
        c[ImGuiCol_ResizeGripActive]      = Alpha(p.active, 0.95f);
        // ---- スクロールバー ----
        c[ImGuiCol_ScrollbarBg]           = Alpha(black, 0.60f);
        c[ImGuiCol_ScrollbarGrab]         = Toned(p, 0.18f, 0.5f);
        c[ImGuiCol_ScrollbarGrabHovered]  = Tinted(p, 0.40f);
        c[ImGuiCol_ScrollbarGrabActive]   = Tinted(p, 0.60f);
        // ---- タブ・ドッキング ----
        c[ImGuiCol_Tab]                       = Tinted(p, 0.08f);
        c[ImGuiCol_TabHovered]                = Alpha(p.hover, 0.80f);
        c[ImGuiCol_TabSelected]               = Tinted(p, 0.42f);
        c[ImGuiCol_TabSelectedOverline]       = p.light;
        c[ImGuiCol_TabDimmed]                 = blackSoft;
        c[ImGuiCol_TabDimmedSelected]         = Tinted(p, 0.20f);
        c[ImGuiCol_TabDimmedSelectedOverline] = Tinted(p, 0.50f);
        c[ImGuiCol_DockingPreview]            = Alpha(p.active, 0.70f);
        // ---- 表・ツリー ----
        c[ImGuiCol_TableHeaderBg]         = Tinted(p, 0.07f);
        c[ImGuiCol_TableBorderStrong]     = Tinted(p, 0.25f);
        c[ImGuiCol_TableBorderLight]      = Toned(p, 0.14f, 0.6f);
        c[ImGuiCol_TableRowBg]            = Gray(0.0f, 0.0f);
        c[ImGuiCol_TableRowBgAlt]         = Gray(1.0f, 0.03f);
        c[ImGuiCol_TreeLines]             = Toned(p, 0.25f, 0.6f);
        // ---- グラフ ----
        c[ImGuiCol_PlotLines]             = Mix(p.light, Gray(0.6f), 0.4f);
        c[ImGuiCol_PlotLinesHovered]      = p.light;
        c[ImGuiCol_PlotHistogram]         = slider;
        c[ImGuiCol_PlotHistogramHovered]  = p.light;
        // ---- ドラッグ&ドロップ・キーボード操作 ----
        c[ImGuiCol_DragDropTarget]        = Alpha(p.light, 0.90f);
        c[ImGuiCol_DragDropTargetBg]      = Alpha(p.accent, 0.25f);
        c[ImGuiCol_UnsavedMarker]         = p.light;
        c[ImGuiCol_NavCursor]             = p.light;
        c[ImGuiCol_NavWindowingHighlight] = Gray(1.0f, 0.70f);
        c[ImGuiCol_NavWindowingDimBg]     = Gray(0.20f, 0.20f);
        return p.id;
    }

    std::string ApplyPreferences() {
        const EditorPreferences& prefs = EditorPreferences::Get();
        const EditorPreferences::CustomColors& cc = prefs.GetCustomColors();
        auto v = [](const EditorPreferences::Rgb& c) { return ImVec4(c.r, c.g, c.b, 1.0f); };
        const Colors custom{ v(cc.background), v(cc.dark), v(cc.accent), v(cc.light) };
        return Apply(prefs.GetTheme(), &custom);
    }

    ImVec4 LightColor() { return gLight; }

    void DrawRule(ImDrawList* drawList, float x0, float x1, float y, float alpha) {
        if (!drawList || x1 <= x0) return;
        // 暗い → 薄い色 → 白 → 薄い色 → 暗い (ロゴのクロームの縁の光り方)
        const ImVec4 white(1.0f, 1.0f, 1.0f, 1.0f);
        const float stops[] = { 0.0f, 0.32f, 0.5f, 0.68f, 1.0f };
        const ImVec4 colors[] = { gRuleDark, gLight, white, gLight, gRuleDark };
        const float alphas[] = { 0.35f, 0.75f, 0.95f, 0.75f, 0.35f };
        for (int i = 0; i < 4; ++i) {
            const float a = x0 + (x1 - x0) * stops[i], b = x0 + (x1 - x0) * stops[i + 1];
            const ImU32 left = ImGui::GetColorU32(Alpha(colors[i], alphas[i] * alpha));
            const ImU32 right = ImGui::GetColorU32(Alpha(colors[i + 1], alphas[i + 1] * alpha));
            drawList->AddRectFilledMultiColor(ImVec2(a, y), ImVec2(b, y + 1.0f), left, right, right, left);
        }
    }

} // namespace EditorTheme
} // namespace EGGEngine

#endif // EGG_EDITOR
