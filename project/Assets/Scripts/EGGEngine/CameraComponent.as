// ============================================================
// CameraComponent.as : エンジン (C++) の CameraComponent コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/CameraComponent.as"
//   CameraComponent c(gameObject);          // このオブジェクトの CameraComponent (同じ物が 2 つ以上なら CameraComponent c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class CameraComponent {
    GameObject gameObject;
    int index = 0;

    CameraComponent() {}
    CameraComponent(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "CameraComponent", index); } }

    // ---- 値 ----
    int cameraIndex { get const { return Native::GetInt(gameObject, "CameraComponent", index, "cameraIndex"); } set { Native::SetInt(gameObject, "CameraComponent", index, "cameraIndex", value); } }
    bool isStarting { get const { return Native::GetBool(gameObject, "CameraComponent", index, "isStarting"); } set { Native::SetBool(gameObject, "CameraComponent", index, "isStarting", value); } }
    float fov { get const { return Native::GetFloat(gameObject, "CameraComponent", index, "fov"); } set { Native::SetFloat(gameObject, "CameraComponent", index, "fov", value); } }
    float nearZ { get const { return Native::GetFloat(gameObject, "CameraComponent", index, "nearZ"); } set { Native::SetFloat(gameObject, "CameraComponent", index, "nearZ", value); } }
    float farZ { get const { return Native::GetFloat(gameObject, "CameraComponent", index, "farZ"); } set { Native::SetFloat(gameObject, "CameraComponent", index, "farZ", value); } }
    float screenCenterX { get const { return Native::GetFloat(gameObject, "CameraComponent", index, "screenCenterX"); } set { Native::SetFloat(gameObject, "CameraComponent", index, "screenCenterX", value); } }
    float screenCenterY { get const { return Native::GetFloat(gameObject, "CameraComponent", index, "screenCenterY"); } set { Native::SetFloat(gameObject, "CameraComponent", index, "screenCenterY", value); } }
}
