// ============================================================
// ParticleEmitter.as : エンジン (C++) の ParticleEmitter コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/ParticleEmitter.as"
//   ParticleEmitter c(gameObject);          // このオブジェクトの ParticleEmitter (同じ物が 2 つ以上なら ParticleEmitter c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class ParticleEmitter {
    GameObject gameObject;
    int index = 0;

    ParticleEmitter() {}
    ParticleEmitter(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "ParticleEmitter", index); } }

    // ---- 値 ----
    string texture { get const { return Native::GetString(gameObject, "ParticleEmitter", index, "texture"); } set { Native::SetString(gameObject, "ParticleEmitter", index, "texture", value); } }
    int maxParticles { get const { return Native::GetInt(gameObject, "ParticleEmitter", index, "maxParticles"); } set { Native::SetInt(gameObject, "ParticleEmitter", index, "maxParticles", value); } }
    bool playOnStart { get const { return Native::GetBool(gameObject, "ParticleEmitter", index, "playOnStart"); } set { Native::SetBool(gameObject, "ParticleEmitter", index, "playOnStart", value); } }
    bool loop { get const { return Native::GetBool(gameObject, "ParticleEmitter", index, "loop"); } set { Native::SetBool(gameObject, "ParticleEmitter", index, "loop", value); } }
    float duration { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "duration"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "duration", value); } }
    float rate { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "rate"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "rate", value); } }
    int burst { get const { return Native::GetInt(gameObject, "ParticleEmitter", index, "burst"); } set { Native::SetInt(gameObject, "ParticleEmitter", index, "burst", value); } }
    string shape { get const { return Native::GetString(gameObject, "ParticleEmitter", index, "shape"); } set { Native::SetString(gameObject, "ParticleEmitter", index, "shape", value); } }
    Vector3 shapeSize { get const { return Native::GetVector3(gameObject, "ParticleEmitter", index, "shapeSize"); } set { Native::SetVector3(gameObject, "ParticleEmitter", index, "shapeSize", value); } }
    float radiusThickness { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "radiusThickness"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "radiusThickness", value); } }
    string meshModel { get const { return Native::GetString(gameObject, "ParticleEmitter", index, "meshModel"); } set { Native::SetString(gameObject, "ParticleEmitter", index, "meshModel", value); } }
    float normalDirection { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "normalDirection"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "normalDirection", value); } }
    Vector3 direction { get const { return Native::GetVector3(gameObject, "ParticleEmitter", index, "direction"); } set { Native::SetVector3(gameObject, "ParticleEmitter", index, "direction", value); } }
    float spread { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "spread"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "spread", value); } }
    float speedMin { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "speedMin"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "speedMin", value); } }
    float speedMax { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "speedMax"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "speedMax", value); } }
    float lifeMin { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "lifeMin"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "lifeMin", value); } }
    float lifeMax { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "lifeMax"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "lifeMax", value); } }
    float sizeStart { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "sizeStart"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "sizeStart", value); } }
    float sizeEnd { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "sizeEnd"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "sizeEnd", value); } }
    float sizeRandom { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "sizeRandom"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "sizeRandom", value); } }
    Color colorStart { get const { return Native::GetColor(gameObject, "ParticleEmitter", index, "colorStart"); } set { Native::SetColor(gameObject, "ParticleEmitter", index, "colorStart", value); } }
    Color colorEnd { get const { return Native::GetColor(gameObject, "ParticleEmitter", index, "colorEnd"); } set { Native::SetColor(gameObject, "ParticleEmitter", index, "colorEnd", value); } }
    float intensity { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "intensity"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "intensity", value); } }
    float twinkle { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "twinkle"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "twinkle", value); } }
    float twinkleSpeed { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "twinkleSpeed"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "twinkleSpeed", value); } }
    Vector3 gravity { get const { return Native::GetVector3(gameObject, "ParticleEmitter", index, "gravity"); } set { Native::SetVector3(gameObject, "ParticleEmitter", index, "gravity", value); } }
    float drag { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "drag"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "drag", value); } }
    float spinMin { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "spinMin"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "spinMin", value); } }
    float spinMax { get const { return Native::GetFloat(gameObject, "ParticleEmitter", index, "spinMax"); } set { Native::SetFloat(gameObject, "ParticleEmitter", index, "spinMax", value); } }
    bool worldSpace { get const { return Native::GetBool(gameObject, "ParticleEmitter", index, "worldSpace"); } set { Native::SetBool(gameObject, "ParticleEmitter", index, "worldSpace", value); } }
    bool useFields { get const { return Native::GetBool(gameObject, "ParticleEmitter", index, "useFields"); } set { Native::SetBool(gameObject, "ParticleEmitter", index, "useFields", value); } }
    string fieldGroup { get const { return Native::GetString(gameObject, "ParticleEmitter", index, "fieldGroup"); } set { Native::SetString(gameObject, "ParticleEmitter", index, "fieldGroup", value); } }
}
