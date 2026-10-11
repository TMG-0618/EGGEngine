#pragma once
// ============================================================
// 組み込みコンポーネント(MoveAction / RotateAction / KeyInput / TransformAnimation /
// TriggerEvent / Respawnable / Rigidbody / Camera / UI / BehaviorTreeAgent)の登録
//   実装は BuiltinComponents.cpp。コンポーネントは登録名(文字列)で作られるので、
//   クラス自体をヘッダに出す必要はない。
// ============================================================
#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    // 組み込みコンポーネントを ComponentRegistry に登録する(何回呼んでもよい。二重登録は無視される)
    void RegisterBuiltinComponents();

} // namespace EGGEngine
