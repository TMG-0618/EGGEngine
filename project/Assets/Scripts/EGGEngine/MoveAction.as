// ============================================================
// MoveAction.as : エンジン (C++) の MoveAction コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/MoveAction.as"
//   MoveAction c(gameObject);          // このオブジェクトの MoveAction (同じ物が 2 つ以上なら MoveAction c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class MoveAction {
    GameObject gameObject;
    int index = 0;

    MoveAction() {}
    MoveAction(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "MoveAction", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "MoveAction" : "MoveAction#" + (index + 1), value);
    }

    // ---- 値 ----
    Vector3 direction { get const { return Native::GetVector3(gameObject, "MoveAction", index, "direction"); } set { Native::SetVector3(gameObject, "MoveAction", index, "direction", value); } }
    float speed { get const { return Native::GetFloat(gameObject, "MoveAction", index, "speed"); } set { Native::SetFloat(gameObject, "MoveAction", index, "speed", value); } }
    bool local { get const { return Native::GetBool(gameObject, "MoveAction", index, "local"); } set { Native::SetBool(gameObject, "MoveAction", index, "local", value); } }
}
