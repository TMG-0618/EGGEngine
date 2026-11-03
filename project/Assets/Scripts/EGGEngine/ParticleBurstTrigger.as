// ============================================================
// ParticleBurstTrigger.as : エンジン (C++) の ParticleBurstTrigger コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/ParticleBurstTrigger.as"
//   ParticleBurstTrigger c(gameObject);          // このオブジェクトの ParticleBurstTrigger (同じ物が 2 つ以上なら ParticleBurstTrigger c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class ParticleBurstTrigger {
    GameObject gameObject;
    int index = 0;

    ParticleBurstTrigger() {}
    ParticleBurstTrigger(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "ParticleBurstTrigger", index); } }

    // ---- 値 ----
    string playEvent { get const { return Native::GetString(gameObject, "ParticleBurstTrigger", index, "playEvent"); } set { Native::SetString(gameObject, "ParticleBurstTrigger", index, "playEvent", value); } }
    int burstOnPlay { get const { return Native::GetInt(gameObject, "ParticleBurstTrigger", index, "burstOnPlay"); } set { Native::SetInt(gameObject, "ParticleBurstTrigger", index, "burstOnPlay", value); } }
    string stopEvent { get const { return Native::GetString(gameObject, "ParticleBurstTrigger", index, "stopEvent"); } set { Native::SetString(gameObject, "ParticleBurstTrigger", index, "stopEvent", value); } }
    int burstOnStop { get const { return Native::GetInt(gameObject, "ParticleBurstTrigger", index, "burstOnStop"); } set { Native::SetInt(gameObject, "ParticleBurstTrigger", index, "burstOnStop", value); } }
    float stopDelay { get const { return Native::GetFloat(gameObject, "ParticleBurstTrigger", index, "stopDelay"); } set { Native::SetFloat(gameObject, "ParticleBurstTrigger", index, "stopDelay", value); } }
    float playFor { get const { return Native::GetFloat(gameObject, "ParticleBurstTrigger", index, "playFor"); } set { Native::SetFloat(gameObject, "ParticleBurstTrigger", index, "playFor", value); } }
}
