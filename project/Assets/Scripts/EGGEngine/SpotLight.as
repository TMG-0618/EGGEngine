// ============================================================
// SpotLight.as : エンジン (C++) の SpotLight コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/SpotLight.as"
//   SpotLight c(gameObject);          // このオブジェクトの SpotLight (同じ物が 2 つ以上なら SpotLight c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class SpotLight {
    GameObject gameObject;
    int index = 0;

    SpotLight() {}
    SpotLight(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "SpotLight", index); } }

    // ---- 値 ----
    bool enabled { get const { return Native::GetBool(gameObject, "SpotLight", index, "enabled"); } set { Native::SetBool(gameObject, "SpotLight", index, "enabled", value); } }
    Color color { get const { return Native::GetColor(gameObject, "SpotLight", index, "color"); } set { Native::SetColor(gameObject, "SpotLight", index, "color", value); } }
    float intensity { get const { return Native::GetFloat(gameObject, "SpotLight", index, "intensity"); } set { Native::SetFloat(gameObject, "SpotLight", index, "intensity", value); } }
    Vector3 direction { get const { return Native::GetVector3(gameObject, "SpotLight", index, "direction"); } set { Native::SetVector3(gameObject, "SpotLight", index, "direction", value); } }
    float distance { get const { return Native::GetFloat(gameObject, "SpotLight", index, "distance"); } set { Native::SetFloat(gameObject, "SpotLight", index, "distance", value); } }
    float decay { get const { return Native::GetFloat(gameObject, "SpotLight", index, "decay"); } set { Native::SetFloat(gameObject, "SpotLight", index, "decay", value); } }
    float angle { get const { return Native::GetFloat(gameObject, "SpotLight", index, "angle"); } set { Native::SetFloat(gameObject, "SpotLight", index, "angle", value); } }
    float falloffStart { get const { return Native::GetFloat(gameObject, "SpotLight", index, "falloffStart"); } set { Native::SetFloat(gameObject, "SpotLight", index, "falloffStart", value); } }
    bool shadows { get const { return Native::GetBool(gameObject, "SpotLight", index, "shadows"); } set { Native::SetBool(gameObject, "SpotLight", index, "shadows", value); } }
}
