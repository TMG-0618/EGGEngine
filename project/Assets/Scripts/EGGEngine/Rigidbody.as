// ============================================================
// Rigidbody.as : エンジン (C++) の Rigidbody コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Rigidbody.as"
//   Rigidbody c(gameObject);          // このオブジェクトの Rigidbody (同じ物が 2 つ以上なら Rigidbody c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Rigidbody {
    GameObject gameObject;
    int index = 0;

    Rigidbody() {}
    Rigidbody(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Rigidbody", index); } }

    // ---- 値 ----
    float mass { get const { return Native::GetFloat(gameObject, "Rigidbody", index, "mass"); } set { Native::SetFloat(gameObject, "Rigidbody", index, "mass", value); } }
    bool isKinematic { get const { return Native::GetBool(gameObject, "Rigidbody", index, "isKinematic"); } set { Native::SetBool(gameObject, "Rigidbody", index, "isKinematic", value); } }
    bool useGravity { get const { return Native::GetBool(gameObject, "Rigidbody", index, "useGravity"); } set { Native::SetBool(gameObject, "Rigidbody", index, "useGravity", value); } }
    float gravity { get const { return Native::GetFloat(gameObject, "Rigidbody", index, "gravity"); } set { Native::SetFloat(gameObject, "Rigidbody", index, "gravity", value); } }
    float groundFriction { get const { return Native::GetFloat(gameObject, "Rigidbody", index, "groundFriction"); } set { Native::SetFloat(gameObject, "Rigidbody", index, "groundFriction", value); } }
    float maxFallSpeed { get const { return Native::GetFloat(gameObject, "Rigidbody", index, "maxFallSpeed"); } set { Native::SetFloat(gameObject, "Rigidbody", index, "maxFallSpeed", value); } }
}
