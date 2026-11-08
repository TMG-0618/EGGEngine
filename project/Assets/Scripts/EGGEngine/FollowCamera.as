// ============================================================
// FollowCamera.as : エンジン (C++) の FollowCamera コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/FollowCamera.as"
//   FollowCamera c(gameObject);          // このオブジェクトの FollowCamera (同じ物が 2 つ以上なら FollowCamera c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class FollowCamera {
    GameObject gameObject;
    int index = 0;

    FollowCamera() {}
    FollowCamera(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "FollowCamera", index); } }

    // ---- 値 ----
    GameObject target { get const { return Native::GetObject(gameObject, "FollowCamera", index, "target"); } set { Native::SetObject(gameObject, "FollowCamera", index, "target", value); } }
    Vector3 offset { get const { return Native::GetVector3(gameObject, "FollowCamera", index, "offset"); } set { Native::SetVector3(gameObject, "FollowCamera", index, "offset", value); } }
    float delay { get const { return Native::GetFloat(gameObject, "FollowCamera", index, "delay"); } set { Native::SetFloat(gameObject, "FollowCamera", index, "delay", value); } }
    bool lookAtTarget { get const { return Native::GetBool(gameObject, "FollowCamera", index, "lookAtTarget"); } set { Native::SetBool(gameObject, "FollowCamera", index, "lookAtTarget", value); } }
    Vector3 lookAtOffset { get const { return Native::GetVector3(gameObject, "FollowCamera", index, "lookAtOffset"); } set { Native::SetVector3(gameObject, "FollowCamera", index, "lookAtOffset", value); } }
}
