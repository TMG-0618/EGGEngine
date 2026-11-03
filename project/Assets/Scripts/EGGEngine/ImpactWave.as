// ============================================================
// ImpactWave.as : エンジン (C++) の ImpactWave コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/ImpactWave.as"
//   ImpactWave c(gameObject);          // このオブジェクトの ImpactWave (同じ物が 2 つ以上なら ImpactWave c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class ImpactWave {
    GameObject gameObject;
    int index = 0;

    ImpactWave() {}
    ImpactWave(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "ImpactWave", index); } }

    // ---- 値 ----
    string event { get const { return Native::GetString(gameObject, "ImpactWave", index, "event"); } set { Native::SetString(gameObject, "ImpactWave", index, "event", value); } }
    GameObject anchor { get const { return Native::GetObject(gameObject, "ImpactWave", index, "anchor"); } set { Native::SetObject(gameObject, "ImpactWave", index, "anchor", value); } }
    Vector3 offset { get const { return Native::GetVector3(gameObject, "ImpactWave", index, "offset"); } set { Native::SetVector3(gameObject, "ImpactWave", index, "offset", value); } }
    bool snapToGround { get const { return Native::GetBool(gameObject, "ImpactWave", index, "snapToGround"); } set { Native::SetBool(gameObject, "ImpactWave", index, "snapToGround", value); } }
    float groundSearch { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "groundSearch"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "groundSearch", value); } }
    float lift { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "lift"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "lift", value); } }
    float duration { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "duration"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "duration", value); } }
    float radiusFrom { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "radiusFrom"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "radiusFrom", value); } }
    float radiusTo { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "radiusTo"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "radiusTo", value); } }
    float heightFrom { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "heightFrom"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "heightFrom", value); } }
    float heightTo { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "heightTo"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "heightTo", value); } }
    float spin { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "spin"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "spin", value); } }
    bool randomTurn { get const { return Native::GetBool(gameObject, "ImpactWave", index, "randomTurn"); } set { Native::SetBool(gameObject, "ImpactWave", index, "randomTurn", value); } }
    bool faceAway { get const { return Native::GetBool(gameObject, "ImpactWave", index, "faceAway"); } set { Native::SetBool(gameObject, "ImpactWave", index, "faceAway", value); } }
    bool alternateFlip { get const { return Native::GetBool(gameObject, "ImpactWave", index, "alternateFlip"); } set { Native::SetBool(gameObject, "ImpactWave", index, "alternateFlip", value); } }
    bool fitToAnchor { get const { return Native::GetBool(gameObject, "ImpactWave", index, "fitToAnchor"); } set { Native::SetBool(gameObject, "ImpactWave", index, "fitToAnchor", value); } }
    Vector3 fitSize { get const { return Native::GetVector3(gameObject, "ImpactWave", index, "fitSize"); } set { Native::SetVector3(gameObject, "ImpactWave", index, "fitSize", value); } }
    GameObject colorObject { get const { return Native::GetObject(gameObject, "ImpactWave", index, "colorObject"); } set { Native::SetObject(gameObject, "ImpactWave", index, "colorObject", value); } }
    Color color { get const { return Native::GetColor(gameObject, "ImpactWave", index, "color"); } set { Native::SetColor(gameObject, "ImpactWave", index, "color", value); } }
    float fadeStart { get const { return Native::GetFloat(gameObject, "ImpactWave", index, "fadeStart"); } set { Native::SetFloat(gameObject, "ImpactWave", index, "fadeStart", value); } }
}
