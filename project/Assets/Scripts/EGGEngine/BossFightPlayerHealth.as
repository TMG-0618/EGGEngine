// ============================================================
// BossFightPlayerHealth.as : エンジン (C++) の BossFightPlayerHealth コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/BossFightPlayerHealth.as"
//   BossFightPlayerHealth c(gameObject);          // このオブジェクトの BossFightPlayerHealth (同じ物が 2 つ以上なら BossFightPlayerHealth c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class BossFightPlayerHealth {
    GameObject gameObject;
    int index = 0;

    BossFightPlayerHealth() {}
    BossFightPlayerHealth(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "BossFightPlayerHealth", index); } }

    // ---- 値 ----
    float health { get const { return Native::GetFloat(gameObject, "BossFightPlayerHealth", index, "health"); } set { Native::SetFloat(gameObject, "BossFightPlayerHealth", index, "health", value); } }
    float damagePerHit { get const { return Native::GetFloat(gameObject, "BossFightPlayerHealth", index, "damagePerHit"); } set { Native::SetFloat(gameObject, "BossFightPlayerHealth", index, "damagePerHit", value); } }
    float invulnerabilityDuration { get const { return Native::GetFloat(gameObject, "BossFightPlayerHealth", index, "invulnerabilityDuration"); } set { Native::SetFloat(gameObject, "BossFightPlayerHealth", index, "invulnerabilityDuration", value); } }
}
