// ============================================================
// PointLight.as : エンジン (C++) の PointLight コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/PointLight.as"
//   PointLight c(gameObject);          // このオブジェクトの PointLight (同じ物が 2 つ以上なら PointLight c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class PointLight {
    GameObject gameObject;
    int index = 0;

    PointLight() {}
    PointLight(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "PointLight", index); } }

    // ---- 値 ----
    bool enabled { get const { return Native::GetBool(gameObject, "PointLight", index, "enabled"); } set { Native::SetBool(gameObject, "PointLight", index, "enabled", value); } }
    Color color { get const { return Native::GetColor(gameObject, "PointLight", index, "color"); } set { Native::SetColor(gameObject, "PointLight", index, "color", value); } }
    float intensity { get const { return Native::GetFloat(gameObject, "PointLight", index, "intensity"); } set { Native::SetFloat(gameObject, "PointLight", index, "intensity", value); } }
    string attenuation { get const { return Native::GetString(gameObject, "PointLight", index, "attenuation"); } set { Native::SetString(gameObject, "PointLight", index, "attenuation", value); } }
    float radius { get const { return Native::GetFloat(gameObject, "PointLight", index, "radius"); } set { Native::SetFloat(gameObject, "PointLight", index, "radius", value); } }
    float decay { get const { return Native::GetFloat(gameObject, "PointLight", index, "decay"); } set { Native::SetFloat(gameObject, "PointLight", index, "decay", value); } }
    bool shadows { get const { return Native::GetBool(gameObject, "PointLight", index, "shadows"); } set { Native::SetBool(gameObject, "PointLight", index, "shadows", value); } }
}
