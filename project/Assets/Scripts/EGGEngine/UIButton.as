// ============================================================
// UIButton.as : エンジン (C++) の UIButton コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UIButton.as"
//   UIButton c(gameObject);          // このオブジェクトの UIButton (同じ物が 2 つ以上なら UIButton c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UIButton {
    GameObject gameObject;
    int index = 0;

    UIButton() {}
    UIButton(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UIButton", index); } }

    // ---- 値 ----
    bool useMouse { get const { return Native::GetBool(gameObject, "UIButton", index, "useMouse"); } set { Native::SetBool(gameObject, "UIButton", index, "useMouse", value); } }
    bool useKeys { get const { return Native::GetBool(gameObject, "UIButton", index, "useKeys"); } set { Native::SetBool(gameObject, "UIButton", index, "useKeys", value); } }
    bool useWASD { get const { return Native::GetBool(gameObject, "UIButton", index, "useWASD"); } set { Native::SetBool(gameObject, "UIButton", index, "useWASD", value); } }
    bool useStick { get const { return Native::GetBool(gameObject, "UIButton", index, "useStick"); } set { Native::SetBool(gameObject, "UIButton", index, "useStick", value); } }
    KeyCode submitKey { get const { return KeyCode(Native::GetInt(gameObject, "UIButton", index, "submitKey")); } set { Native::SetInt(gameObject, "UIButton", index, "submitKey", int(value)); } }
    KeyCode submitKey2 { get const { return KeyCode(Native::GetInt(gameObject, "UIButton", index, "submitKey2")); } set { Native::SetInt(gameObject, "UIButton", index, "submitKey2", int(value)); } }
    string submitPad { get const { return Native::GetString(gameObject, "UIButton", index, "submitPad"); } set { Native::SetString(gameObject, "UIButton", index, "submitPad", value); } }
    GameObject navUp { get const { return Native::GetObject(gameObject, "UIButton", index, "navUp"); } set { Native::SetObject(gameObject, "UIButton", index, "navUp", value); } }
    GameObject navDown { get const { return Native::GetObject(gameObject, "UIButton", index, "navDown"); } set { Native::SetObject(gameObject, "UIButton", index, "navDown", value); } }
    GameObject navLeft { get const { return Native::GetObject(gameObject, "UIButton", index, "navLeft"); } set { Native::SetObject(gameObject, "UIButton", index, "navLeft", value); } }
    GameObject navRight { get const { return Native::GetObject(gameObject, "UIButton", index, "navRight"); } set { Native::SetObject(gameObject, "UIButton", index, "navRight", value); } }
    bool selectedOnStart { get const { return Native::GetBool(gameObject, "UIButton", index, "selectedOnStart"); } set { Native::SetBool(gameObject, "UIButton", index, "selectedOnStart", value); } }
    float highlightScale { get const { return Native::GetFloat(gameObject, "UIButton", index, "highlightScale"); } set { Native::SetFloat(gameObject, "UIButton", index, "highlightScale", value); } }
    float scaleSpeed { get const { return Native::GetFloat(gameObject, "UIButton", index, "scaleSpeed"); } set { Native::SetFloat(gameObject, "UIButton", index, "scaleSpeed", value); } }
    Color highlightColor { get const { return Native::GetColor(gameObject, "UIButton", index, "highlightColor"); } set { Native::SetColor(gameObject, "UIButton", index, "highlightColor", value); } }
    string onClick { get const { return Native::GetString(gameObject, "UIButton", index, "onClick"); } set { Native::SetString(gameObject, "UIButton", index, "onClick", value); } }
    string scene { get const { return Native::GetString(gameObject, "UIButton", index, "scene"); } set { Native::SetString(gameObject, "UIButton", index, "scene", value); } }
    string transition { get const { return Native::GetString(gameObject, "UIButton", index, "transition"); } set { Native::SetString(gameObject, "UIButton", index, "transition", value); } }
    GameObject target { get const { return Native::GetObject(gameObject, "UIButton", index, "target"); } set { Native::SetObject(gameObject, "UIButton", index, "target", value); } }
    string clickEvent { get const { return Native::GetString(gameObject, "UIButton", index, "clickEvent"); } set { Native::SetString(gameObject, "UIButton", index, "clickEvent", value); } }
}
