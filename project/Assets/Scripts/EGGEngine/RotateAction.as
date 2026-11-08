// ============================================================
// RotateAction.as : エンジン (C++) の RotateAction コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/RotateAction.as"
//   RotateAction c(gameObject);          // このオブジェクトの RotateAction (同じ物が 2 つ以上なら RotateAction c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class RotateAction {
    GameObject gameObject;
    int index = 0;

    RotateAction() {}
    RotateAction(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "RotateAction", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "RotateAction" : "RotateAction#" + (index + 1), value);
    }

    // ---- 値 ----
    Vector3 axis { get const { return Native::GetVector3(gameObject, "RotateAction", index, "axis"); } set { Native::SetVector3(gameObject, "RotateAction", index, "axis", value); } }
    float speed { get const { return Native::GetFloat(gameObject, "RotateAction", index, "speed"); } set { Native::SetFloat(gameObject, "RotateAction", index, "speed", value); } }
}
