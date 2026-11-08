// ============================================================
// UICanvas.as : エンジン (C++) の UICanvas コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UICanvas.as"
//   UICanvas c(gameObject);          // このオブジェクトの UICanvas (同じ物が 2 つ以上なら UICanvas c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UICanvas {
    GameObject gameObject;
    int index = 0;

    UICanvas() {}
    UICanvas(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UICanvas", index); } }

    // ---- 値 ----
    int sortOrder { get const { return Native::GetInt(gameObject, "UICanvas", index, "sortOrder"); } set { Native::SetInt(gameObject, "UICanvas", index, "sortOrder", value); } }
}
