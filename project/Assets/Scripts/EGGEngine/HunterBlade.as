// ============================================================
// HunterBlade.as : エンジン (C++) の HunterBlade コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/HunterBlade.as"
//   HunterBlade c(gameObject);          // このオブジェクトの HunterBlade (同じ物が 2 つ以上なら HunterBlade c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class HunterBlade {
    GameObject gameObject;
    int index = 0;

    HunterBlade() {}
    HunterBlade(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "HunterBlade", index); } }

    // ---- 値 ----
    string targetTag { get const { return Native::GetString(gameObject, "HunterBlade", index, "targetTag"); } set { Native::SetString(gameObject, "HunterBlade", index, "targetTag", value); } }
}
