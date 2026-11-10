#pragma once
// ============================================================
// EditorTheme : エディタ (ImGui) の色のテーマ
//   Editor > Editor Settings で切り替える。選んだテーマは各自の UserSettings/EditorPreferences.json に保存される
//
//   どのテーマも「黒っぽい背景 + 1 色の差し色」の組み合わせ。
//   差し色の 4 段階 (基本・乗せたとき・押したとき・薄い色) と、背景の黒に混ぜる色み (tint) だけで、
//   ImGui の全部の色を決める。新しいテーマは EditorTheme.cpp の表に 1 行足すだけで増やせる。
//
//   Custom (カスタム) : 背景・暗い色・差し色・薄い色の 4 色を自分で決めるテーマ (各自の設定に保存)。
//                       乗せたとき・押したときの色は、差し色と薄い色の間から自動で作る
//
//   形 (どのテーマも共通) : EGGEngine のロゴに合わせたシャープな見た目。角を丸めず (0)、ウィンドウ・入力欄・ボタンに
//                         1px の細い枠線を引く。メニューバーの下には、ロゴの縁のような銀色の線 (DrawRule) を引く
//   初期値は Chrome (クローム) : ロゴと同じ、ガンメタルの黒 + 銀色
// ============================================================
#ifdef EGG_EDITOR

#include <string>
#include <vector>

#include "externals/imgui/imgui.h"

namespace EGGEngine {
namespace EditorTheme {

    constexpr const char* kCustomId = "Custom";

    // テーマを決める 4 色 (メニューの色見本と同じ並び)
    struct Colors {
        ImVec4 background;      // 背景 (ウィンドウ・入力欄の黒)
        ImVec4 dark;            // 暗い色 (選択中のタイトルバー・タブ・枠線などの、色みのある黒)
        ImVec4 accent;          // 差し色 (ボタン・選択)
        ImVec4 light;           // 薄い色 (チェックマーク・スライダーのつまみなど)
    };

    struct Info {
        const char* id;         // 保存に使う名前 (例: "Dawn")
        const char* label;      // メニューに出す名前 (例: "Dawn (暁)")
        Colors colors;          // 見本の色
    };

    // 登録されているテーマの一覧 (1 番目が初期値の Chrome。Custom は含まない)
    const std::vector<Info>& List();

    // id のテーマの 4 色 (カスタムの初期値・コピー用)
    Colors ColorsOf(const std::string& id);

    // id のテーマを ImGui に反映する。id が Custom なら custom の 4 色を使う。
    // 見つからなければ Chrome。戻り値は実際に使ったテーマの id
    std::string Apply(const std::string& id, const Colors* custom = nullptr);

    // 各自の設定 (UserSettings/EditorPreferences.json) のテーマを反映する (Custom なら保存されている 4 色で)
    std::string ApplyPreferences();

    // 今のテーマの「薄い色」(銀色の線・FPS の文字などに使う)
    ImVec4 LightColor();
    // ロゴの縁のような、横向きの銀色の線 (両端は暗く、真ん中が明るい)。y の高さに 1px で引く
    void DrawRule(ImDrawList* drawList, float x0, float x1, float y, float alpha = 1.0f);

} // namespace EditorTheme
} // namespace EGGEngine

#endif // EGG_EDITOR
