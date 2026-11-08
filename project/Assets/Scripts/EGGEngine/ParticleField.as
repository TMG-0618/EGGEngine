// ============================================================
// ParticleField.as : エンジン (C++) の ParticleField コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/ParticleField.as"
//   ParticleField c(gameObject);          // このオブジェクトの ParticleField (同じ物が 2 つ以上なら ParticleField c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class ParticleField {
    GameObject gameObject;
    int index = 0;

    ParticleField() {}
    ParticleField(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "ParticleField", index); } }

    // ---- 値 ----
    string fieldType { get const { return Native::GetString(gameObject, "ParticleField", index, "fieldType"); } set { Native::SetString(gameObject, "ParticleField", index, "fieldType", value); } }
    Vector3 size { get const { return Native::GetVector3(gameObject, "ParticleField", index, "size"); } set { Native::SetVector3(gameObject, "ParticleField", index, "size", value); } }
    Vector3 direction { get const { return Native::GetVector3(gameObject, "ParticleField", index, "direction"); } set { Native::SetVector3(gameObject, "ParticleField", index, "direction", value); } }
    float strength { get const { return Native::GetFloat(gameObject, "ParticleField", index, "strength"); } set { Native::SetFloat(gameObject, "ParticleField", index, "strength", value); } }
    bool localSpace { get const { return Native::GetBool(gameObject, "ParticleField", index, "localSpace"); } set { Native::SetBool(gameObject, "ParticleField", index, "localSpace", value); } }
    float vortexPull { get const { return Native::GetFloat(gameObject, "ParticleField", index, "vortexPull"); } set { Native::SetFloat(gameObject, "ParticleField", index, "vortexPull", value); } }
    float frequency { get const { return Native::GetFloat(gameObject, "ParticleField", index, "frequency"); } set { Native::SetFloat(gameObject, "ParticleField", index, "frequency", value); } }
    float falloff { get const { return Native::GetFloat(gameObject, "ParticleField", index, "falloff"); } set { Native::SetFloat(gameObject, "ParticleField", index, "falloff", value); } }
    string group { get const { return Native::GetString(gameObject, "ParticleField", index, "group"); } set { Native::SetString(gameObject, "ParticleField", index, "group", value); } }
    bool showEffect { get const { return Native::GetBool(gameObject, "ParticleField", index, "showEffect"); } set { Native::SetBool(gameObject, "ParticleField", index, "showEffect", value); } }
}
