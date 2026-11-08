// ============================================================
// SwitchCamera.as : エンジン (C++) の SwitchCamera コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/SwitchCamera.as"
//   SwitchCamera c(gameObject);          // このオブジェクトの SwitchCamera (同じ物が 2 つ以上なら SwitchCamera c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class SwitchCamera {
    GameObject gameObject;
    int index = 0;

    SwitchCamera() {}
    SwitchCamera(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "SwitchCamera", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "SwitchCamera" : "SwitchCamera#" + (index + 1), value);
    }

    // ---- 値 ----
    int cameraIndex { get const { return Native::GetInt(gameObject, "SwitchCamera", index, "cameraIndex"); } set { Native::SetInt(gameObject, "SwitchCamera", index, "cameraIndex", value); } }
}
