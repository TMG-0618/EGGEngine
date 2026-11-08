// ============================================================
// TransformAnimation.as : エンジン (C++) の TransformAnimation コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/TransformAnimation.as"
//   TransformAnimation c(gameObject);          // このオブジェクトの TransformAnimation (同じ物が 2 つ以上なら TransformAnimation c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class TransformAnimation {
    GameObject gameObject;
    int index = 0;

    TransformAnimation() {}
    TransformAnimation(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "TransformAnimation", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "TransformAnimation" : "TransformAnimation#" + (index + 1), value);
    }

    // ---- 値 ----
    bool playOnStart { get const { return Native::GetBool(gameObject, "TransformAnimation", index, "playOnStart"); } set { Native::SetBool(gameObject, "TransformAnimation", index, "playOnStart", value); } }
    float delay { get const { return Native::GetFloat(gameObject, "TransformAnimation", index, "delay"); } set { Native::SetFloat(gameObject, "TransformAnimation", index, "delay", value); } }
    bool loop { get const { return Native::GetBool(gameObject, "TransformAnimation", index, "loop"); } set { Native::SetBool(gameObject, "TransformAnimation", index, "loop", value); } }
    float speed { get const { return Native::GetFloat(gameObject, "TransformAnimation", index, "speed"); } set { Native::SetFloat(gameObject, "TransformAnimation", index, "speed", value); } }
    string interpolation { get const { return Native::GetString(gameObject, "TransformAnimation", index, "interpolation"); } set { Native::SetString(gameObject, "TransformAnimation", index, "interpolation", value); } }
    bool animatePosition { get const { return Native::GetBool(gameObject, "TransformAnimation", index, "animatePosition"); } set { Native::SetBool(gameObject, "TransformAnimation", index, "animatePosition", value); } }
    bool animateRotation { get const { return Native::GetBool(gameObject, "TransformAnimation", index, "animateRotation"); } set { Native::SetBool(gameObject, "TransformAnimation", index, "animateRotation", value); } }
    bool animateScale { get const { return Native::GetBool(gameObject, "TransformAnimation", index, "animateScale"); } set { Native::SetBool(gameObject, "TransformAnimation", index, "animateScale", value); } }
    bool animateJoint { get const { return Native::GetBool(gameObject, "TransformAnimation", index, "animateJoint"); } set { Native::SetBool(gameObject, "TransformAnimation", index, "animateJoint", value); } }
}
