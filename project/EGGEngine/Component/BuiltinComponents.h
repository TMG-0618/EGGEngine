#pragma once
// ============================================================
// 組み込みコンポーネント(カメラ・描画・物理・アニメーション・入力・イベント・AI・エフェクト・オーディオ・UI)の登録と、
// Add Component の分類 (見出し)
//   実装は BuiltinComponents.cpp。コンポーネントは登録名(文字列)で作られるので、
//   クラス自体をヘッダに出す必要はない。
// ============================================================
#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    // 組み込みコンポーネントを ComponentRegistry に登録する(何回呼んでもよい。二重登録は無視される)
    void RegisterBuiltinComponents();

    // Add Component の見出しの並び順 (ComponentRegistry::CategoryOf の値)。
    // 見出しの無いコンポーネントは、スクリプトなら kScriptCategory、C++ なら kGameCategory に入る
    const std::vector<std::string>& ComponentCategoryOrder();
    constexpr const char* kScriptCategory = "スクリプト";
    constexpr const char* kGameCategory = "ゲーム (C++)";

} // namespace EGGEngine
