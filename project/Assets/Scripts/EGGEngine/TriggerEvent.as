// ============================================================
// TriggerEvent.as : エンジン (C++) の TriggerEvent コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/TriggerEvent.as"
//   TriggerEvent c(gameObject);          // このオブジェクトの TriggerEvent (同じ物が 2 つ以上なら TriggerEvent c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class TriggerEvent {
    GameObject gameObject;
    int index = 0;

    TriggerEvent() {}
    TriggerEvent(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "TriggerEvent", index); } }

    // ---- 値 ----
    string filterTag { get const { return Native::GetString(gameObject, "TriggerEvent", index, "filterTag"); } set { Native::SetString(gameObject, "TriggerEvent", index, "filterTag", value); } }
    string eventName { get const { return Native::GetString(gameObject, "TriggerEvent", index, "eventName"); } set { Native::SetString(gameObject, "TriggerEvent", index, "eventName", value); } }
    bool deactivateSelf { get const { return Native::GetBool(gameObject, "TriggerEvent", index, "deactivateSelf"); } set { Native::SetBool(gameObject, "TriggerEvent", index, "deactivateSelf", value); } }
    float respawnAfter { get const { return Native::GetFloat(gameObject, "TriggerEvent", index, "respawnAfter"); } set { Native::SetFloat(gameObject, "TriggerEvent", index, "respawnAfter", value); } }
    string respawnOnEvent { get const { return Native::GetString(gameObject, "TriggerEvent", index, "respawnOnEvent"); } set { Native::SetString(gameObject, "TriggerEvent", index, "respawnOnEvent", value); } }
}
