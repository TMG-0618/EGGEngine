// ============================================================
// ModelAnimator.as : エンジン (C++) の ModelAnimator コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/ModelAnimator.as"
//   ModelAnimator c(gameObject);          // このオブジェクトの ModelAnimator (同じ物が 2 つ以上なら ModelAnimator c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class ModelAnimator {
    GameObject gameObject;
    int index = 0;

    ModelAnimator() {}
    ModelAnimator(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "ModelAnimator", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "ModelAnimator" : "ModelAnimator#" + (index + 1), value);
    }

    // ---- 値 ----
    string clip { get const { return Native::GetString(gameObject, "ModelAnimator", index, "clip"); } set { Native::SetString(gameObject, "ModelAnimator", index, "clip", value); } }
    bool playOnStart { get const { return Native::GetBool(gameObject, "ModelAnimator", index, "playOnStart"); } set { Native::SetBool(gameObject, "ModelAnimator", index, "playOnStart", value); } }
    string loop { get const { return Native::GetString(gameObject, "ModelAnimator", index, "loop"); } set { Native::SetString(gameObject, "ModelAnimator", index, "loop", value); } }
    float speed { get const { return Native::GetFloat(gameObject, "ModelAnimator", index, "speed"); } set { Native::SetFloat(gameObject, "ModelAnimator", index, "speed", value); } }
    float startTime { get const { return Native::GetFloat(gameObject, "ModelAnimator", index, "startTime"); } set { Native::SetFloat(gameObject, "ModelAnimator", index, "startTime", value); } }
    bool previewInEditor { get const { return Native::GetBool(gameObject, "ModelAnimator", index, "previewInEditor"); } set { Native::SetBool(gameObject, "ModelAnimator", index, "previewInEditor", value); } }
}
