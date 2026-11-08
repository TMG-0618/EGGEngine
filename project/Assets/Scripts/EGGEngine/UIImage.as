// ============================================================
// UIImage.as : エンジン (C++) の UIImage コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UIImage.as"
//   UIImage c(gameObject);          // このオブジェクトの UIImage (同じ物が 2 つ以上なら UIImage c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UIImage {
    GameObject gameObject;
    int index = 0;

    UIImage() {}
    UIImage(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UIImage", index); } }

    // ---- 値 ----
    string texture { get const { return Native::GetString(gameObject, "UIImage", index, "texture"); } set { Native::SetString(gameObject, "UIImage", index, "texture", value); } }
    float width { get const { return Native::GetFloat(gameObject, "UIImage", index, "width"); } set { Native::SetFloat(gameObject, "UIImage", index, "width", value); } }
    float height { get const { return Native::GetFloat(gameObject, "UIImage", index, "height"); } set { Native::SetFloat(gameObject, "UIImage", index, "height", value); } }
    Color color { get const { return Native::GetColor(gameObject, "UIImage", index, "color"); } set { Native::SetColor(gameObject, "UIImage", index, "color", value); } }
}
