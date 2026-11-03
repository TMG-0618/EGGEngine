// ============================================================
// BossProjectile.as : エンジン (C++) の BossProjectile コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/BossProjectile.as"
//   BossProjectile c(gameObject);          // このオブジェクトの BossProjectile (同じ物が 2 つ以上なら BossProjectile c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class BossProjectile {
    GameObject gameObject;
    int index = 0;

    BossProjectile() {}
    BossProjectile(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "BossProjectile", index); } }

    // ---- 値 ----
    GameObject target { get const { return Native::GetObject(gameObject, "BossProjectile", index, "target"); } set { Native::SetObject(gameObject, "BossProjectile", index, "target", value); } }
    float speed { get const { return Native::GetFloat(gameObject, "BossProjectile", index, "speed"); } set { Native::SetFloat(gameObject, "BossProjectile", index, "speed", value); } }
    float lifetime { get const { return Native::GetFloat(gameObject, "BossProjectile", index, "lifetime"); } set { Native::SetFloat(gameObject, "BossProjectile", index, "lifetime", value); } }
}
