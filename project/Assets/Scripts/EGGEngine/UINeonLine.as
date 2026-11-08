// ============================================================
// UINeonLine.as : エンジン (C++) の UINeonLine コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/UINeonLine.as"
//   UINeonLine c(gameObject);          // このオブジェクトの UINeonLine (同じ物が 2 つ以上なら UINeonLine c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class UINeonLine {
    GameObject gameObject;
    int index = 0;

    UINeonLine() {}
    UINeonLine(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "UINeonLine", index); } }

    // ---- 値 ----
    string mode { get const { return Native::GetString(gameObject, "UINeonLine", index, "mode"); } set { Native::SetString(gameObject, "UINeonLine", index, "mode", value); } }
    float width { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "width"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "width", value); } }
    float height { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "height"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "height", value); } }
    Color coreColor { get const { return Native::GetColor(gameObject, "UINeonLine", index, "coreColor"); } set { Native::SetColor(gameObject, "UINeonLine", index, "coreColor", value); } }
    float coreWidth { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "coreWidth"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "coreWidth", value); } }
    Color glowColor { get const { return Native::GetColor(gameObject, "UINeonLine", index, "glowColor"); } set { Native::SetColor(gameObject, "UINeonLine", index, "glowColor", value); } }
    float glowWidth { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "glowWidth"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "glowWidth", value); } }
    float fadeLeft { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "fadeLeft"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "fadeLeft", value); } }
    float fadeRight { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "fadeRight"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "fadeRight", value); } }
    float headRadius { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "headRadius"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "headRadius", value); } }
    float headBoost { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "headBoost"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "headBoost", value); } }
    float opacity { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "opacity"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "opacity", value); } }
    bool additive { get const { return Native::GetBool(gameObject, "UINeonLine", index, "additive"); } set { Native::SetBool(gameObject, "UINeonLine", index, "additive", value); } }
    string max { get const { return Native::GetString(gameObject, "UINeonLine", index, "max"); } set { Native::SetString(gameObject, "UINeonLine", index, "max", value); } }
    string data { get const { return Native::GetString(gameObject, "UINeonLine", index, "data"); } set { Native::SetString(gameObject, "UINeonLine", index, "data", value); } }
    float preview { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "preview"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "preview", value); } }
    float bpm { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "bpm"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "bpm", value); } }
    float weakBpm { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "weakBpm"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "weakBpm", value); } }
    float sweepTime { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "sweepTime"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "sweepTime", value); } }
    float amplitude { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "amplitude"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "amplitude", value); } }
    float minAmplitude { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "minAmplitude"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "minAmplitude", value); } }
    float smoothSpeed { get const { return Native::GetFloat(gameObject, "UINeonLine", index, "smoothSpeed"); } set { Native::SetFloat(gameObject, "UINeonLine", index, "smoothSpeed", value); } }
    bool flatlineAtZero { get const { return Native::GetBool(gameObject, "UINeonLine", index, "flatlineAtZero"); } set { Native::SetBool(gameObject, "UINeonLine", index, "flatlineAtZero", value); } }
    string pointsName { get const { return Native::GetString(gameObject, "UINeonLine", index, "pointsName"); } set { Native::SetString(gameObject, "UINeonLine", index, "pointsName", value); } }
}
