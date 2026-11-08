// ============================================================
// UIGauge.as : エンジン (C++) の UIGauge コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UIGauge.as"
//   UIGauge c(gameObject);          // このオブジェクトの UIGauge (同じ物が 2 つ以上なら UIGauge c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UIGauge {
    GameObject gameObject;
    int index = 0;

    UIGauge() {}
    UIGauge(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UIGauge", index); } }

    // ---- 値 ----
    string max { get const { return Native::GetString(gameObject, "UIGauge", index, "max"); } set { Native::SetString(gameObject, "UIGauge", index, "max", value); } }
    string data { get const { return Native::GetString(gameObject, "UIGauge", index, "data"); } set { Native::SetString(gameObject, "UIGauge", index, "data", value); } }
    string direction { get const { return Native::GetString(gameObject, "UIGauge", index, "direction"); } set { Native::SetString(gameObject, "UIGauge", index, "direction", value); } }
    float smoothSpeed { get const { return Native::GetFloat(gameObject, "UIGauge", index, "smoothSpeed"); } set { Native::SetFloat(gameObject, "UIGauge", index, "smoothSpeed", value); } }
    float preview { get const { return Native::GetFloat(gameObject, "UIGauge", index, "preview"); } set { Native::SetFloat(gameObject, "UIGauge", index, "preview", value); } }
    float fillStart { get const { return Native::GetFloat(gameObject, "UIGauge", index, "fillStart"); } set { Native::SetFloat(gameObject, "UIGauge", index, "fillStart", value); } }
    float fillEnd { get const { return Native::GetFloat(gameObject, "UIGauge", index, "fillEnd"); } set { Native::SetFloat(gameObject, "UIGauge", index, "fillEnd", value); } }
}
