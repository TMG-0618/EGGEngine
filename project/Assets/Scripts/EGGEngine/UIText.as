// ============================================================
// UIText.as : エンジン (C++) の UIText コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UIText.as"
//   UIText c(gameObject);          // このオブジェクトの UIText (同じ物が 2 つ以上なら UIText c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UIText {
    GameObject gameObject;
    int index = 0;

    UIText() {}
    UIText(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UIText", index); } }

    // ---- 値 ----
    string text { get const { return Native::GetString(gameObject, "UIText", index, "text"); } set { Native::SetString(gameObject, "UIText", index, "text", value); } }
    string fontFile { get const { return Native::GetString(gameObject, "UIText", index, "fontFile"); } set { Native::SetString(gameObject, "UIText", index, "fontFile", value); } }
    string font { get const { return Native::GetString(gameObject, "UIText", index, "font"); } set { Native::SetString(gameObject, "UIText", index, "font", value); } }
    float fontSize { get const { return Native::GetFloat(gameObject, "UIText", index, "fontSize"); } set { Native::SetFloat(gameObject, "UIText", index, "fontSize", value); } }
    float letterSpacing { get const { return Native::GetFloat(gameObject, "UIText", index, "letterSpacing"); } set { Native::SetFloat(gameObject, "UIText", index, "letterSpacing", value); } }
    float lineSpacing { get const { return Native::GetFloat(gameObject, "UIText", index, "lineSpacing"); } set { Native::SetFloat(gameObject, "UIText", index, "lineSpacing", value); } }
    bool bold { get const { return Native::GetBool(gameObject, "UIText", index, "bold"); } set { Native::SetBool(gameObject, "UIText", index, "bold", value); } }
    string align { get const { return Native::GetString(gameObject, "UIText", index, "align"); } set { Native::SetString(gameObject, "UIText", index, "align", value); } }
    Color color { get const { return Native::GetColor(gameObject, "UIText", index, "color"); } set { Native::SetColor(gameObject, "UIText", index, "color", value); } }
    float outline { get const { return Native::GetFloat(gameObject, "UIText", index, "outline"); } set { Native::SetFloat(gameObject, "UIText", index, "outline", value); } }
    Color outlineColor { get const { return Native::GetColor(gameObject, "UIText", index, "outlineColor"); } set { Native::SetColor(gameObject, "UIText", index, "outlineColor", value); } }
    bool shadow { get const { return Native::GetBool(gameObject, "UIText", index, "shadow"); } set { Native::SetBool(gameObject, "UIText", index, "shadow", value); } }
    Color shadowColor { get const { return Native::GetColor(gameObject, "UIText", index, "shadowColor"); } set { Native::SetColor(gameObject, "UIText", index, "shadowColor", value); } }
    float shadowOffsetX { get const { return Native::GetFloat(gameObject, "UIText", index, "shadowOffsetX"); } set { Native::SetFloat(gameObject, "UIText", index, "shadowOffsetX", value); } }
    float shadowOffsetY { get const { return Native::GetFloat(gameObject, "UIText", index, "shadowOffsetY"); } set { Native::SetFloat(gameObject, "UIText", index, "shadowOffsetY", value); } }
    string appear { get const { return Native::GetString(gameObject, "UIText", index, "appear"); } set { Native::SetString(gameObject, "UIText", index, "appear", value); } }
    float appearInterval { get const { return Native::GetFloat(gameObject, "UIText", index, "appearInterval"); } set { Native::SetFloat(gameObject, "UIText", index, "appearInterval", value); } }
    bool appearLoop { get const { return Native::GetBool(gameObject, "UIText", index, "appearLoop"); } set { Native::SetBool(gameObject, "UIText", index, "appearLoop", value); } }
    string motion { get const { return Native::GetString(gameObject, "UIText", index, "motion"); } set { Native::SetString(gameObject, "UIText", index, "motion", value); } }
    float motionSpeed { get const { return Native::GetFloat(gameObject, "UIText", index, "motionSpeed"); } set { Native::SetFloat(gameObject, "UIText", index, "motionSpeed", value); } }
    float motionStrength { get const { return Native::GetFloat(gameObject, "UIText", index, "motionStrength"); } set { Native::SetFloat(gameObject, "UIText", index, "motionStrength", value); } }
    string bindEvent { get const { return Native::GetString(gameObject, "UIText", index, "bindEvent"); } set { Native::SetString(gameObject, "UIText", index, "bindEvent", value); } }
    string bindFormat { get const { return Native::GetString(gameObject, "UIText", index, "bindFormat"); } set { Native::SetString(gameObject, "UIText", index, "bindFormat", value); } }
}
