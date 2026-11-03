// ============================================================
// QuestEndDirector.as : エンジン (C++) の QuestEndDirector コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/QuestEndDirector.as"
//   QuestEndDirector c(gameObject);          // このオブジェクトの QuestEndDirector (同じ物が 2 つ以上なら QuestEndDirector c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class QuestEndDirector {
    GameObject gameObject;
    int index = 0;

    QuestEndDirector() {}
    QuestEndDirector(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "QuestEndDirector", index); } }

    // ---- 値 ----
    GameObject player { get const { return Native::GetObject(gameObject, "QuestEndDirector", index, "player"); } set { Native::SetObject(gameObject, "QuestEndDirector", index, "player", value); } }
    GameObject boss { get const { return Native::GetObject(gameObject, "QuestEndDirector", index, "boss"); } set { Native::SetObject(gameObject, "QuestEndDirector", index, "boss", value); } }
    GameObject failedText { get const { return Native::GetObject(gameObject, "QuestEndDirector", index, "failedText"); } set { Native::SetObject(gameObject, "QuestEndDirector", index, "failedText", value); } }
    float orbitRadius { get const { return Native::GetFloat(gameObject, "QuestEndDirector", index, "orbitRadius"); } set { Native::SetFloat(gameObject, "QuestEndDirector", index, "orbitRadius", value); } }
    float orbitHeight { get const { return Native::GetFloat(gameObject, "QuestEndDirector", index, "orbitHeight"); } set { Native::SetFloat(gameObject, "QuestEndDirector", index, "orbitHeight", value); } }
    string clearTransition { get const { return Native::GetString(gameObject, "QuestEndDirector", index, "clearTransition"); } set { Native::SetString(gameObject, "QuestEndDirector", index, "clearTransition", value); } }
    string failTransition { get const { return Native::GetString(gameObject, "QuestEndDirector", index, "failTransition"); } set { Native::SetString(gameObject, "QuestEndDirector", index, "failTransition", value); } }
}
