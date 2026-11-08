// ============================================================
// IK.as : エンジン (C++) の IK コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/IK.as"
//   IK c(gameObject);          // このオブジェクトの IK (同じ物が 2 つ以上なら IK c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class IK {
    GameObject gameObject;
    int index = 0;

    IK() {}
    IK(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "IK", index); } }

    // ---- 値 ----
    int chainLength { get const { return Native::GetInt(gameObject, "IK", index, "chainLength"); } set { Native::SetInt(gameObject, "IK", index, "chainLength", value); } }
    bool includeSelf { get const { return Native::GetBool(gameObject, "IK", index, "includeSelf"); } set { Native::SetBool(gameObject, "IK", index, "includeSelf", value); } }
    string targetMode { get const { return Native::GetString(gameObject, "IK", index, "targetMode"); } set { Native::SetString(gameObject, "IK", index, "targetMode", value); } }
    GameObject target { get const { return Native::GetObject(gameObject, "IK", index, "target"); } set { Native::SetObject(gameObject, "IK", index, "target", value); } }
    Vector3 targetOffset { get const { return Native::GetVector3(gameObject, "IK", index, "targetOffset"); } set { Native::SetVector3(gameObject, "IK", index, "targetOffset", value); } }
    Vector3 effector { get const { return Native::GetVector3(gameObject, "IK", index, "effector"); } set { Native::SetVector3(gameObject, "IK", index, "effector", value); } }
    float weight { get const { return Native::GetFloat(gameObject, "IK", index, "weight"); } set { Native::SetFloat(gameObject, "IK", index, "weight", value); } }
    int iterations { get const { return Native::GetInt(gameObject, "IK", index, "iterations"); } set { Native::SetInt(gameObject, "IK", index, "iterations", value); } }
    float tolerance { get const { return Native::GetFloat(gameObject, "IK", index, "tolerance"); } set { Native::SetFloat(gameObject, "IK", index, "tolerance", value); } }
    float rayHeight { get const { return Native::GetFloat(gameObject, "IK", index, "rayHeight"); } set { Native::SetFloat(gameObject, "IK", index, "rayHeight", value); } }
    float maxDrop { get const { return Native::GetFloat(gameObject, "IK", index, "maxDrop"); } set { Native::SetFloat(gameObject, "IK", index, "maxDrop", value); } }
    float footOffset { get const { return Native::GetFloat(gameObject, "IK", index, "footOffset"); } set { Native::SetFloat(gameObject, "IK", index, "footOffset", value); } }
}
