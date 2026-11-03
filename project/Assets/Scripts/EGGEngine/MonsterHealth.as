// ============================================================
// MonsterHealth.as : エンジン (C++) の MonsterHealth コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/MonsterHealth.as"
//   MonsterHealth c(gameObject);          // このオブジェクトの MonsterHealth (同じ物が 2 つ以上なら MonsterHealth c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class MonsterHealth {
    GameObject gameObject;
    int index = 0;

    MonsterHealth() {}
    MonsterHealth(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "MonsterHealth", index); } }

    // ---- 値 ----
    float maxHealth { get const { return Native::GetFloat(gameObject, "MonsterHealth", index, "maxHealth"); } set { Native::SetFloat(gameObject, "MonsterHealth", index, "maxHealth", value); } }
    GameObject hpBarFill { get const { return Native::GetObject(gameObject, "MonsterHealth", index, "hpBarFill"); } set { Native::SetObject(gameObject, "MonsterHealth", index, "hpBarFill", value); } }
    string gaugeName { get const { return Native::GetString(gameObject, "MonsterHealth", index, "gaugeName"); } set { Native::SetString(gameObject, "MonsterHealth", index, "gaugeName", value); } }
}
