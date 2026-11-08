// ============================================================
// KeyInput.as : エンジン (C++) の KeyInput コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/KeyInput.as"
//   KeyInput c(gameObject);          // このオブジェクトの KeyInput (同じ物が 2 つ以上なら KeyInput c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class KeyInput {
    GameObject gameObject;
    int index = 0;

    KeyInput() {}
    KeyInput(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "KeyInput", index); } }

    // ---- 値 ----
    string target { get const { return Native::GetString(gameObject, "KeyInput", index, "target"); } set { Native::SetString(gameObject, "KeyInput", index, "target", value); } }
    KeyCode positiveKey { get const { return KeyCode(Native::GetInt(gameObject, "KeyInput", index, "positiveKey")); } set { Native::SetInt(gameObject, "KeyInput", index, "positiveKey", int(value)); } }
    KeyCode negativeKey { get const { return KeyCode(Native::GetInt(gameObject, "KeyInput", index, "negativeKey")); } set { Native::SetInt(gameObject, "KeyInput", index, "negativeKey", int(value)); } }
    string mode { get const { return Native::GetString(gameObject, "KeyInput", index, "mode"); } set { Native::SetString(gameObject, "KeyInput", index, "mode", value); } }
    string padAxis { get const { return Native::GetString(gameObject, "KeyInput", index, "padAxis"); } set { Native::SetString(gameObject, "KeyInput", index, "padAxis", value); } }
    float scale { get const { return Native::GetFloat(gameObject, "KeyInput", index, "scale"); } set { Native::SetFloat(gameObject, "KeyInput", index, "scale", value); } }
}
