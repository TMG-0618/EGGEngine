// ============================================================
// CameraRig.as : エンジン (C++) の CameraRig コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/CameraRig.as"
//   CameraRig c(gameObject);          // このオブジェクトの CameraRig (同じ物が 2 つ以上なら CameraRig c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class CameraRig {
    GameObject gameObject;
    int index = 0;

    CameraRig() {}
    CameraRig(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "CameraRig", index); } }

    // ---- 値 ----
    GameObject target { get const { return Native::GetObject(gameObject, "CameraRig", index, "target"); } set { Native::SetObject(gameObject, "CameraRig", index, "target", value); } }
    Vector3 lookAtOffset { get const { return Native::GetVector3(gameObject, "CameraRig", index, "lookAtOffset"); } set { Native::SetVector3(gameObject, "CameraRig", index, "lookAtOffset", value); } }
    string pattern { get const { return Native::GetString(gameObject, "CameraRig", index, "pattern"); } set { Native::SetString(gameObject, "CameraRig", index, "pattern", value); } }
    Vector3 followOffset { get const { return Native::GetVector3(gameObject, "CameraRig", index, "followOffset"); } set { Native::SetVector3(gameObject, "CameraRig", index, "followOffset", value); } }
    float distanceScale { get const { return Native::GetFloat(gameObject, "CameraRig", index, "distanceScale"); } set { Native::SetFloat(gameObject, "CameraRig", index, "distanceScale", value); } }
    float followDelay { get const { return Native::GetFloat(gameObject, "CameraRig", index, "followDelay"); } set { Native::SetFloat(gameObject, "CameraRig", index, "followDelay", value); } }
    float blendTime { get const { return Native::GetFloat(gameObject, "CameraRig", index, "blendTime"); } set { Native::SetFloat(gameObject, "CameraRig", index, "blendTime", value); } }
    bool useAreas { get const { return Native::GetBool(gameObject, "CameraRig", index, "useAreas"); } set { Native::SetBool(gameObject, "CameraRig", index, "useAreas", value); } }
    bool silhouette { get const { return Native::GetBool(gameObject, "CameraRig", index, "silhouette"); } set { Native::SetBool(gameObject, "CameraRig", index, "silhouette", value); } }
    Color silhouetteColor { get const { return Native::GetColor(gameObject, "CameraRig", index, "silhouetteColor"); } set { Native::SetColor(gameObject, "CameraRig", index, "silhouetteColor", value); } }
    bool cutout { get const { return Native::GetBool(gameObject, "CameraRig", index, "cutout"); } set { Native::SetBool(gameObject, "CameraRig", index, "cutout", value); } }
    float cutoutRadius { get const { return Native::GetFloat(gameObject, "CameraRig", index, "cutoutRadius"); } set { Native::SetFloat(gameObject, "CameraRig", index, "cutoutRadius", value); } }
    bool dissolve { get const { return Native::GetBool(gameObject, "CameraRig", index, "dissolve"); } set { Native::SetBool(gameObject, "CameraRig", index, "dissolve", value); } }
    float dissolveDistance { get const { return Native::GetFloat(gameObject, "CameraRig", index, "dissolveDistance"); } set { Native::SetFloat(gameObject, "CameraRig", index, "dissolveDistance", value); } }
    float dissolveDotSize { get const { return Native::GetFloat(gameObject, "CameraRig", index, "dissolveDotSize"); } set { Native::SetFloat(gameObject, "CameraRig", index, "dissolveDotSize", value); } }
    bool pushIn { get const { return Native::GetBool(gameObject, "CameraRig", index, "pushIn"); } set { Native::SetBool(gameObject, "CameraRig", index, "pushIn", value); } }
    string occluderTag { get const { return Native::GetString(gameObject, "CameraRig", index, "occluderTag"); } set { Native::SetString(gameObject, "CameraRig", index, "occluderTag", value); } }
    bool debugDraw { get const { return Native::GetBool(gameObject, "CameraRig", index, "debugDraw"); } set { Native::SetBool(gameObject, "CameraRig", index, "debugDraw", value); } }
}
