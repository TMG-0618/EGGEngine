// ============================================================
// MonkeyBoss2D.as : エンジン (C++) の MonkeyBoss2D コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/MonkeyBoss2D.as"
//   MonkeyBoss2D c(gameObject);          // このオブジェクトの MonkeyBoss2D (同じ物が 2 つ以上なら MonkeyBoss2D c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class MonkeyBoss2D {
    GameObject gameObject;
    int index = 0;

    MonkeyBoss2D() {}
    MonkeyBoss2D(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "MonkeyBoss2D", index); } }

    // ---- 値 ----
    GameObject target { get const { return Native::GetObject(gameObject, "MonkeyBoss2D", index, "target"); } set { Native::SetObject(gameObject, "MonkeyBoss2D", index, "target", value); } }
    GameObject slamHitbox { get const { return Native::GetObject(gameObject, "MonkeyBoss2D", index, "slamHitbox"); } set { Native::SetObject(gameObject, "MonkeyBoss2D", index, "slamHitbox", value); } }
    GameObject scratchHitbox { get const { return Native::GetObject(gameObject, "MonkeyBoss2D", index, "scratchHitbox"); } set { Native::SetObject(gameObject, "MonkeyBoss2D", index, "scratchHitbox", value); } }
    GameObject bodyHitbox { get const { return Native::GetObject(gameObject, "MonkeyBoss2D", index, "bodyHitbox"); } set { Native::SetObject(gameObject, "MonkeyBoss2D", index, "bodyHitbox", value); } }
    GameObject shockwaveHitbox { get const { return Native::GetObject(gameObject, "MonkeyBoss2D", index, "shockwaveHitbox"); } set { Native::SetObject(gameObject, "MonkeyBoss2D", index, "shockwaveHitbox", value); } }
    float closeRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "closeRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "closeRange", value); } }
    float meleeApproachRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "meleeApproachRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "meleeApproachRange", value); } }
    float slamRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "slamRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "slamRange", value); } }
    float scratchRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "scratchRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "scratchRange", value); } }
    float dashRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "dashRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "dashRange", value); } }
    float jumpRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "jumpRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "jumpRange", value); } }
    float closeSpeed { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "closeSpeed"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "closeSpeed", value); } }
    float farSpeed { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "farSpeed"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "farSpeed", value); } }
    float farMinDistance { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "farMinDistance"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "farMinDistance", value); } }
    float farMaxDistance { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "farMaxDistance"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "farMaxDistance", value); } }
    float dashSpeed { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "dashSpeed"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "dashSpeed", value); } }
    float jumpHeight { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "jumpHeight"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "jumpHeight", value); } }
    float groundOffset { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "groundOffset"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "groundOffset", value); } }
    float scratchLunge { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "scratchLunge"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "scratchLunge", value); } }
    float arenaMinX { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "arenaMinX"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "arenaMinX", value); } }
    float arenaMaxX { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "arenaMaxX"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "arenaMaxX", value); } }
    float animationSpeed { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "animationSpeed"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "animationSpeed", value); } }
    float retreatLimit { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "retreatLimit"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "retreatLimit", value); } }
    float pressureRange { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "pressureRange"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "pressureRange", value); } }
    float pressureDelay { get const { return Native::GetFloat(gameObject, "MonkeyBoss2D", index, "pressureDelay"); } set { Native::SetFloat(gameObject, "MonkeyBoss2D", index, "pressureDelay", value); } }
}
