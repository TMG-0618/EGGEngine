// ============================================================
// DifficultySetter.as : エンジン (C++) の DifficultySetter コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/DifficultySetter.as"
//   DifficultySetter c(gameObject);          // このオブジェクトの DifficultySetter (同じ物が 2 つ以上なら DifficultySetter c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class DifficultySetter {
    GameObject gameObject;
    int index = 0;

    DifficultySetter() {}
    DifficultySetter(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "DifficultySetter", index); } }

    // ---- 値 ----
    string difficulty { get const { return Native::GetString(gameObject, "DifficultySetter", index, "difficulty"); } set { Native::SetString(gameObject, "DifficultySetter", index, "difficulty", value); } }
    string event { get const { return Native::GetString(gameObject, "DifficultySetter", index, "event"); } set { Native::SetString(gameObject, "DifficultySetter", index, "event", value); } }
    bool onStart { get const { return Native::GetBool(gameObject, "DifficultySetter", index, "onStart"); } set { Native::SetBool(gameObject, "DifficultySetter", index, "onStart", value); } }
    bool onTrigger { get const { return Native::GetBool(gameObject, "DifficultySetter", index, "onTrigger"); } set { Native::SetBool(gameObject, "DifficultySetter", index, "onTrigger", value); } }
    string triggerTag { get const { return Native::GetString(gameObject, "DifficultySetter", index, "triggerTag"); } set { Native::SetString(gameObject, "DifficultySetter", index, "triggerTag", value); } }
    string changedEvent { get const { return Native::GetString(gameObject, "DifficultySetter", index, "changedEvent"); } set { Native::SetString(gameObject, "DifficultySetter", index, "changedEvent", value); } }
}
