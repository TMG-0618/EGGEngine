// ============================================================
// BehaviorTreeAgent.as : エンジン (C++) の BehaviorTreeAgent コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/BehaviorTreeAgent.as"
//   BehaviorTreeAgent c(gameObject);          // このオブジェクトの BehaviorTreeAgent (同じ物が 2 つ以上なら BehaviorTreeAgent c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class BehaviorTreeAgent {
    GameObject gameObject;
    int index = 0;

    BehaviorTreeAgent() {}
    BehaviorTreeAgent(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "BehaviorTreeAgent", index); } }

    // ---- 値 ----
    string tree { get const { return Native::GetString(gameObject, "BehaviorTreeAgent", index, "tree"); } set { Native::SetString(gameObject, "BehaviorTreeAgent", index, "tree", value); } }
    float tickInterval { get const { return Native::GetFloat(gameObject, "BehaviorTreeAgent", index, "tickInterval"); } set { Native::SetFloat(gameObject, "BehaviorTreeAgent", index, "tickInterval", value); } }
    string initialIntent { get const { return Native::GetString(gameObject, "BehaviorTreeAgent", index, "initialIntent"); } set { Native::SetString(gameObject, "BehaviorTreeAgent", index, "initialIntent", value); } }
    string eventPrefix { get const { return Native::GetString(gameObject, "BehaviorTreeAgent", index, "eventPrefix"); } set { Native::SetString(gameObject, "BehaviorTreeAgent", index, "eventPrefix", value); } }
}
