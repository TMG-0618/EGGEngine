// ============================================================
// UIScreen.as : エンジン (C++) の UIScreen コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UIScreen.as"
//   UIScreen c(gameObject);          // このオブジェクトの UIScreen (同じ物が 2 つ以上なら UIScreen c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UIScreen {
    GameObject gameObject;
    int index = 0;

    UIScreen() {}
    UIScreen(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UIScreen", index); } }

    // ---- 値 ----
    string mode { get const { return Native::GetString(gameObject, "UIScreen", index, "mode"); } set { Native::SetString(gameObject, "UIScreen", index, "mode", value); } }
    bool startOpen { get const { return Native::GetBool(gameObject, "UIScreen", index, "startOpen"); } set { Native::SetBool(gameObject, "UIScreen", index, "startOpen", value); } }
    KeyCode toggleKey { get const { return KeyCode(Native::GetInt(gameObject, "UIScreen", index, "toggleKey")); } set { Native::SetInt(gameObject, "UIScreen", index, "toggleKey", int(value)); } }
    bool toggleWithStart { get const { return Native::GetBool(gameObject, "UIScreen", index, "toggleWithStart"); } set { Native::SetBool(gameObject, "UIScreen", index, "toggleWithStart", value); } }
    KeyCode closeKey { get const { return KeyCode(Native::GetInt(gameObject, "UIScreen", index, "closeKey")); } set { Native::SetInt(gameObject, "UIScreen", index, "closeKey", int(value)); } }
    string closePad { get const { return Native::GetString(gameObject, "UIScreen", index, "closePad"); } set { Native::SetString(gameObject, "UIScreen", index, "closePad", value); } }
    bool focusButtons { get const { return Native::GetBool(gameObject, "UIScreen", index, "focusButtons"); } set { Native::SetBool(gameObject, "UIScreen", index, "focusButtons", value); } }
    Color backdrop { get const { return Native::GetColor(gameObject, "UIScreen", index, "backdrop"); } set { Native::SetColor(gameObject, "UIScreen", index, "backdrop", value); } }
    string openAnimation { get const { return Native::GetString(gameObject, "UIScreen", index, "openAnimation"); } set { Native::SetString(gameObject, "UIScreen", index, "openAnimation", value); } }
    float popDistance { get const { return Native::GetFloat(gameObject, "UIScreen", index, "popDistance"); } set { Native::SetFloat(gameObject, "UIScreen", index, "popDistance", value); } }
    float popTime { get const { return Native::GetFloat(gameObject, "UIScreen", index, "popTime"); } set { Native::SetFloat(gameObject, "UIScreen", index, "popTime", value); } }
    float popOvershoot { get const { return Native::GetFloat(gameObject, "UIScreen", index, "popOvershoot"); } set { Native::SetFloat(gameObject, "UIScreen", index, "popOvershoot", value); } }
    float closeSpeed { get const { return Native::GetFloat(gameObject, "UIScreen", index, "closeSpeed"); } set { Native::SetFloat(gameObject, "UIScreen", index, "closeSpeed", value); } }
}
