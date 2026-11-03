// ============================================================
// TrainingDummy.as : エンジン (C++) の TrainingDummy コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/TrainingDummy.as"
//   TrainingDummy c(gameObject);          // このオブジェクトの TrainingDummy (同じ物が 2 つ以上なら TrainingDummy c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class TrainingDummy {
    GameObject gameObject;
    int index = 0;

    TrainingDummy() {}
    TrainingDummy(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "TrainingDummy", index); } }

    // ---- 値 ----
    float refillDelay { get const { return Native::GetFloat(gameObject, "TrainingDummy", index, "refillDelay"); } set { Native::SetFloat(gameObject, "TrainingDummy", index, "refillDelay", value); } }
    float comboReset { get const { return Native::GetFloat(gameObject, "TrainingDummy", index, "comboReset"); } set { Native::SetFloat(gameObject, "TrainingDummy", index, "comboReset", value); } }
    float wobbleAngle { get const { return Native::GetFloat(gameObject, "TrainingDummy", index, "wobbleAngle"); } set { Native::SetFloat(gameObject, "TrainingDummy", index, "wobbleAngle", value); } }
    string totalEvent { get const { return Native::GetString(gameObject, "TrainingDummy", index, "totalEvent"); } set { Native::SetString(gameObject, "TrainingDummy", index, "totalEvent", value); } }
}
