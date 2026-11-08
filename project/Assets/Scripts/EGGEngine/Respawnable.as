// ============================================================
// Respawnable.as : エンジン (C++) の Respawnable コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Respawnable.as"
//   Respawnable c(gameObject);          // このオブジェクトの Respawnable (同じ物が 2 つ以上なら Respawnable c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Respawnable {
    GameObject gameObject;
    int index = 0;

    Respawnable() {}
    Respawnable(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Respawnable", index); } }

    // ---- 値 ----
    string respawnEvent { get const { return Native::GetString(gameObject, "Respawnable", index, "respawnEvent"); } set { Native::SetString(gameObject, "Respawnable", index, "respawnEvent", value); } }
    string checkpointEvent { get const { return Native::GetString(gameObject, "Respawnable", index, "checkpointEvent"); } set { Native::SetString(gameObject, "Respawnable", index, "checkpointEvent", value); } }
}
