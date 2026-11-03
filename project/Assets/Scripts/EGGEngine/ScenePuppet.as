// ============================================================
// ScenePuppet.as : エンジン (C++) の ScenePuppet コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/ScenePuppet.as"
//   ScenePuppet c(gameObject);          // このオブジェクトの ScenePuppet (同じ物が 2 つ以上なら ScenePuppet c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class ScenePuppet {
    GameObject gameObject;
    int index = 0;

    ScenePuppet() {}
    ScenePuppet(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "ScenePuppet", index); } }

    // ---- 値 ----
    string mode { get const { return Native::GetString(gameObject, "ScenePuppet", index, "mode"); } set { Native::SetString(gameObject, "ScenePuppet", index, "mode", value); } }
    float speed { get const { return Native::GetFloat(gameObject, "ScenePuppet", index, "speed"); } set { Native::SetFloat(gameObject, "ScenePuppet", index, "speed", value); } }
}
