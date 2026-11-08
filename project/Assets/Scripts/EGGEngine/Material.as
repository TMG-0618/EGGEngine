// ============================================================
// Material.as : エンジン (C++) の Material コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Material.as"
//   Material c(gameObject);          // このオブジェクトの Material (同じ物が 2 つ以上なら Material c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Material {
    GameObject gameObject;
    int index = 0;

    Material() {}
    Material(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Material", index); } }

    // ---- 値 ----
    string applyPreset { get const { return Native::GetString(gameObject, "Material", index, "applyPreset"); } set { Native::SetString(gameObject, "Material", index, "applyPreset", value); } }
    string graph { get const { return Native::GetString(gameObject, "Material", index, "graph"); } set { Native::SetString(gameObject, "Material", index, "graph", value); } }
    Color baseColor { get const { return Native::GetColor(gameObject, "Material", index, "baseColor"); } set { Native::SetColor(gameObject, "Material", index, "baseColor", value); } }
    string baseMap { get const { return Native::GetString(gameObject, "Material", index, "baseMap"); } set { Native::SetString(gameObject, "Material", index, "baseMap", value); } }
    float metallic { get const { return Native::GetFloat(gameObject, "Material", index, "metallic"); } set { Native::SetFloat(gameObject, "Material", index, "metallic", value); } }
    float roughness { get const { return Native::GetFloat(gameObject, "Material", index, "roughness"); } set { Native::SetFloat(gameObject, "Material", index, "roughness", value); } }
    string metallicRoughnessMap { get const { return Native::GetString(gameObject, "Material", index, "metallicRoughnessMap"); } set { Native::SetString(gameObject, "Material", index, "metallicRoughnessMap", value); } }
    string normalMap { get const { return Native::GetString(gameObject, "Material", index, "normalMap"); } set { Native::SetString(gameObject, "Material", index, "normalMap", value); } }
    float normalStrength { get const { return Native::GetFloat(gameObject, "Material", index, "normalStrength"); } set { Native::SetFloat(gameObject, "Material", index, "normalStrength", value); } }
    string normalMapFormat { get const { return Native::GetString(gameObject, "Material", index, "normalMapFormat"); } set { Native::SetString(gameObject, "Material", index, "normalMapFormat", value); } }
    string occlusionMap { get const { return Native::GetString(gameObject, "Material", index, "occlusionMap"); } set { Native::SetString(gameObject, "Material", index, "occlusionMap", value); } }
    float occlusionStrength { get const { return Native::GetFloat(gameObject, "Material", index, "occlusionStrength"); } set { Native::SetFloat(gameObject, "Material", index, "occlusionStrength", value); } }
    Color emissionColor { get const { return Native::GetColor(gameObject, "Material", index, "emissionColor"); } set { Native::SetColor(gameObject, "Material", index, "emissionColor", value); } }
    float emissionIntensity { get const { return Native::GetFloat(gameObject, "Material", index, "emissionIntensity"); } set { Native::SetFloat(gameObject, "Material", index, "emissionIntensity", value); } }
    string emissionMap { get const { return Native::GetString(gameObject, "Material", index, "emissionMap"); } set { Native::SetString(gameObject, "Material", index, "emissionMap", value); } }
    float tilingX { get const { return Native::GetFloat(gameObject, "Material", index, "tilingX"); } set { Native::SetFloat(gameObject, "Material", index, "tilingX", value); } }
    float tilingY { get const { return Native::GetFloat(gameObject, "Material", index, "tilingY"); } set { Native::SetFloat(gameObject, "Material", index, "tilingY", value); } }
    float offsetX { get const { return Native::GetFloat(gameObject, "Material", index, "offsetX"); } set { Native::SetFloat(gameObject, "Material", index, "offsetX", value); } }
    float offsetY { get const { return Native::GetFloat(gameObject, "Material", index, "offsetY"); } set { Native::SetFloat(gameObject, "Material", index, "offsetY", value); } }
    float specular { get const { return Native::GetFloat(gameObject, "Material", index, "specular"); } set { Native::SetFloat(gameObject, "Material", index, "specular", value); } }
    float environmentReflections { get const { return Native::GetFloat(gameObject, "Material", index, "environmentReflections"); } set { Native::SetFloat(gameObject, "Material", index, "environmentReflections", value); } }
}
