#pragma once
// ============================================================
// EditorTheme : エディタ (ImGui) の色のテーマ
//   Editor > Editor Settings で切り替える。選んだテーマは各自の UserSettings/EditorPreferences.json に保存される
//
//   どのテーマも「黒っぽい背景 + 1 色の差し色」の組み合わせ。
//   差し色の 4 段階 (基本・乗せたとき・押したとき・薄い色) と、背景の黒に混ぜる色み (tint) だけで、
//   ImGui の全部の色を決める。新しいテーマは EditorTheme.cpp の表に 1 行足すだけで増やせる。
// ============================================================
#ifdef EGG_EDITOR

#include <string>
#include <vector>

#include "externals/imgui/imgui.h"

namespace EGGEngine {
namespace EditorTheme {

    struct Info {
        const char* id;         // 保存に使う名前 (例: "Dawn")
        const char* label;      // メニューに出す名前 (例: "Dawn (暁)")
        ImVec4 dark;            // 見本の色 : 背景の黒
        ImVec4 accent;          // 見本の色 : 差し色
        ImVec4 light;           // 見本の色 : 薄い差し色
    };

    // 登録されているテーマの一覧 (1 番目が初期値の Dawn)
    const std::vector<Info>& List();

    // id のテーマを ImGui に反映する。見つからなければ Dawn。戻り値は実際に使ったテーマの id
    std::string Apply(const std::string& id);

} // namespace EditorTheme
} // namespace EGGEngine

#endif // EGG_EDITOR
