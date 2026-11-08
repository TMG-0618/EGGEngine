// ============================================================
// CameraArea.as : エンジン (C++) の CameraArea コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/CameraArea.as"
//   CameraArea c(gameObject);          // このオブジェクトの CameraArea (同じ物が 2 つ以上なら CameraArea c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class CameraArea {
    GameObject gameObject;
    int index = 0;

    CameraArea() {}
    CameraArea(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "CameraArea", index); } }

    // ---- 値 ----
    string shape { get const { return Native::GetString(gameObject, "CameraArea", index, "shape"); } set { Native::SetString(gameObject, "CameraArea", index, "shape", value); } }
    Vector3 size { get const { return Native::GetVector3(gameObject, "CameraArea", index, "size"); } set { Native::SetVector3(gameObject, "CameraArea", index, "size", value); } }
    float radius { get const { return Native::GetFloat(gameObject, "CameraArea", index, "radius"); } set { Native::SetFloat(gameObject, "CameraArea", index, "radius", value); } }
    float height { get const { return Native::GetFloat(gameObject, "CameraArea", index, "height"); } set { Native::SetFloat(gameObject, "CameraArea", index, "height", value); } }
    int priority { get const { return Native::GetInt(gameObject, "CameraArea", index, "priority"); } set { Native::SetInt(gameObject, "CameraArea", index, "priority", value); } }
    string pattern { get const { return Native::GetString(gameObject, "CameraArea", index, "pattern"); } set { Native::SetString(gameObject, "CameraArea", index, "pattern", value); } }
    float blendTime { get const { return Native::GetFloat(gameObject, "CameraArea", index, "blendTime"); } set { Native::SetFloat(gameObject, "CameraArea", index, "blendTime", value); } }
    float fov { get const { return Native::GetFloat(gameObject, "CameraArea", index, "fov"); } set { Native::SetFloat(gameObject, "CameraArea", index, "fov", value); } }
    Vector3 followOffset { get const { return Native::GetVector3(gameObject, "CameraArea", index, "followOffset"); } set { Native::SetVector3(gameObject, "CameraArea", index, "followOffset", value); } }
    float distanceScale { get const { return Native::GetFloat(gameObject, "CameraArea", index, "distanceScale"); } set { Native::SetFloat(gameObject, "CameraArea", index, "distanceScale", value); } }
    Vector3 cameraPosition { get const { return Native::GetVector3(gameObject, "CameraArea", index, "cameraPosition"); } set { Native::SetVector3(gameObject, "CameraArea", index, "cameraPosition", value); } }
    Vector3 cameraRotation { get const { return Native::GetVector3(gameObject, "CameraArea", index, "cameraRotation"); } set { Native::SetVector3(gameObject, "CameraArea", index, "cameraRotation", value); } }
    float railSmoothing { get const { return Native::GetFloat(gameObject, "CameraArea", index, "railSmoothing"); } set { Native::SetFloat(gameObject, "CameraArea", index, "railSmoothing", value); } }
    Vector3 railLookOffset { get const { return Native::GetVector3(gameObject, "CameraArea", index, "railLookOffset"); } set { Native::SetVector3(gameObject, "CameraArea", index, "railLookOffset", value); } }
}
