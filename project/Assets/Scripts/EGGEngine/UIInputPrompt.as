// ============================================================
// UIInputPrompt.as : エンジン (C++) の UIInputPrompt コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UIInputPrompt.as"
//   UIInputPrompt c(gameObject);          // このオブジェクトの UIInputPrompt (同じ物が 2 つ以上なら UIInputPrompt c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UIInputPrompt {
    GameObject gameObject;
    int index = 0;

    UIInputPrompt() {}
    UIInputPrompt(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UIInputPrompt", index); } }

    // ---- 値 ----
    string device { get const { return Native::GetString(gameObject, "UIInputPrompt", index, "device"); } set { Native::SetString(gameObject, "UIInputPrompt", index, "device", value); } }
    string padButton { get const { return Native::GetString(gameObject, "UIInputPrompt", index, "padButton"); } set { Native::SetString(gameObject, "UIInputPrompt", index, "padButton", value); } }
    KeyCode key { get const { return KeyCode(Native::GetInt(gameObject, "UIInputPrompt", index, "key")); } set { Native::SetInt(gameObject, "UIInputPrompt", index, "key", int(value)); } }
    float pressScale { get const { return Native::GetFloat(gameObject, "UIInputPrompt", index, "pressScale"); } set { Native::SetFloat(gameObject, "UIInputPrompt", index, "pressScale", value); } }
}
