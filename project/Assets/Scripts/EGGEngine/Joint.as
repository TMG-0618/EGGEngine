// ============================================================
// Joint.as : エンジン (C++) の Joint コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Joint.as"
//   Joint c(gameObject);          // このオブジェクトの Joint (同じ物が 2 つ以上なら Joint c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Joint {
    GameObject gameObject;
    int index = 0;

    Joint() {}
    Joint(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Joint", index); } }

    // ---- 値 ----
    string jointType { get const { return Native::GetString(gameObject, "Joint", index, "jointType"); } set { Native::SetString(gameObject, "Joint", index, "jointType", value); } }
    Vector3 anchor { get const { return Native::GetVector3(gameObject, "Joint", index, "anchor"); } set { Native::SetVector3(gameObject, "Joint", index, "anchor", value); } }
    Vector3 anchorNormal { get const { return Native::GetVector3(gameObject, "Joint", index, "anchorNormal"); } set { Native::SetVector3(gameObject, "Joint", index, "anchorNormal", value); } }
    string axisSpace { get const { return Native::GetString(gameObject, "Joint", index, "axisSpace"); } set { Native::SetString(gameObject, "Joint", index, "axisSpace", value); } }
    string hingeAxis { get const { return Native::GetString(gameObject, "Joint", index, "hingeAxis"); } set { Native::SetString(gameObject, "Joint", index, "hingeAxis", value); } }
    Vector3 angle { get const { return Native::GetVector3(gameObject, "Joint", index, "angle"); } set { Native::SetVector3(gameObject, "Joint", index, "angle", value); } }
    bool useLimits { get const { return Native::GetBool(gameObject, "Joint", index, "useLimits"); } set { Native::SetBool(gameObject, "Joint", index, "useLimits", value); } }
    Vector3 minAngle { get const { return Native::GetVector3(gameObject, "Joint", index, "minAngle"); } set { Native::SetVector3(gameObject, "Joint", index, "minAngle", value); } }
    Vector3 maxAngle { get const { return Native::GetVector3(gameObject, "Joint", index, "maxAngle"); } set { Native::SetVector3(gameObject, "Joint", index, "maxAngle", value); } }
    float followSpeed { get const { return Native::GetFloat(gameObject, "Joint", index, "followSpeed"); } set { Native::SetFloat(gameObject, "Joint", index, "followSpeed", value); } }
}
