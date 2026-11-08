// ============================================================
// UISlider.as : エンジン (C++) の UISlider コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UISlider.as"
//   UISlider c(gameObject);          // このオブジェクトの UISlider (同じ物が 2 つ以上なら UISlider c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UISlider {
    GameObject gameObject;
    int index = 0;

    UISlider() {}
    UISlider(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UISlider", index); } }

    // ---- 値 ----
    string target { get const { return Native::GetString(gameObject, "UISlider", index, "target"); } set { Native::SetString(gameObject, "UISlider", index, "target", value); } }
    float value_ { get const { return Native::GetFloat(gameObject, "UISlider", index, "value"); } set { Native::SetFloat(gameObject, "UISlider", index, "value", value); } }
    float step { get const { return Native::GetFloat(gameObject, "UISlider", index, "step"); } set { Native::SetFloat(gameObject, "UISlider", index, "step", value); } }
    GameObject fill { get const { return Native::GetObject(gameObject, "UISlider", index, "fill"); } set { Native::SetObject(gameObject, "UISlider", index, "fill", value); } }
    GameObject knob { get const { return Native::GetObject(gameObject, "UISlider", index, "knob"); } set { Native::SetObject(gameObject, "UISlider", index, "knob", value); } }
    float inset { get const { return Native::GetFloat(gameObject, "UISlider", index, "inset"); } set { Native::SetFloat(gameObject, "UISlider", index, "inset", value); } }
    GameObject valueText { get const { return Native::GetObject(gameObject, "UISlider", index, "valueText"); } set { Native::SetObject(gameObject, "UISlider", index, "valueText", value); } }
}
