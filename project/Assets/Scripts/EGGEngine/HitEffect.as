// ============================================================
// HitEffect.as : エンジン (C++) の HitEffect コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/HitEffect.as"
//   HitEffect c(gameObject);          // このオブジェクトの HitEffect (同じ物が 2 つ以上なら HitEffect c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class HitEffect {
    GameObject gameObject;
    int index = 0;

    HitEffect() {}
    HitEffect(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "HitEffect", index); } }

    // ---- 値 ----
    float lifetime { get const { return Native::GetFloat(gameObject, "HitEffect", index, "lifetime"); } set { Native::SetFloat(gameObject, "HitEffect", index, "lifetime", value); } }
    float strongScale { get const { return Native::GetFloat(gameObject, "HitEffect", index, "strongScale"); } set { Native::SetFloat(gameObject, "HitEffect", index, "strongScale", value); } }
}
