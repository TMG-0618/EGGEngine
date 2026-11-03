// ============================================================
// HunterPlayerController.as : エンジン (C++) の HunterPlayerController コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/HunterPlayerController.as"
//   HunterPlayerController c(gameObject);          // このオブジェクトの HunterPlayerController (同じ物が 2 つ以上なら HunterPlayerController c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class HunterPlayerController {
    GameObject gameObject;
    int index = 0;

    HunterPlayerController() {}
    HunterPlayerController(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "HunterPlayerController", index); } }

    // ---- 値 ----
    GameObject hurtbox { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hurtbox"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hurtbox", value); } }
    GameObject hurtboxCrouch { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hurtboxCrouch"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hurtboxCrouch", value); } }
    GameObject hitFront { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitFront"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitFront", value); } }
    GameObject hitThrust { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitThrust"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitThrust", value); } }
    GameObject hitWide { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitWide"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitWide", value); } }
    GameObject hitHelm { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitHelm"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitHelm", value); } }
    GameObject hitSweep { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitSweep"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitSweep", value); } }
    GameObject gaugeFill { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "gaugeFill"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "gaugeFill", value); } }
    GameObject enhancedFrame { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "enhancedFrame"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "enhancedFrame", value); } }
    GameObject enhancedTimeFill { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "enhancedTimeFill"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "enhancedTimeFill", value); } }
    GameObject staminaFill { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "staminaFill"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "staminaFill", value); } }
    GameObject hitSpark { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitSpark"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitSpark", value); } }
    GameObject hitFlash { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitFlash"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitFlash", value); } }
    GameObject hitEffect { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "hitEffect"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "hitEffect", value); } }
    GameObject helmSlashEffect { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "helmSlashEffect"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "helmSlashEffect", value); } }
    GameObject damageText { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "damageText"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "damageText", value); } }
    GameObject camera { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "camera"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "camera", value); } }
    GameObject heldPotion { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "heldPotion"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "heldPotion", value); } }
    GameObject lockMarker { get const { return Native::GetObject(gameObject, "HunterPlayerController", index, "lockMarker"); } set { Native::SetObject(gameObject, "HunterPlayerController", index, "lockMarker", value); } }
    KeyCode leftKey { get const { return KeyCode(Native::GetInt(gameObject, "HunterPlayerController", index, "leftKey")); } set { Native::SetInt(gameObject, "HunterPlayerController", index, "leftKey", int(value)); } }
    KeyCode rightKey { get const { return KeyCode(Native::GetInt(gameObject, "HunterPlayerController", index, "rightKey")); } set { Native::SetInt(gameObject, "HunterPlayerController", index, "rightKey", int(value)); } }
    KeyCode rollKey { get const { return KeyCode(Native::GetInt(gameObject, "HunterPlayerController", index, "rollKey")); } set { Native::SetInt(gameObject, "HunterPlayerController", index, "rollKey", int(value)); } }
    KeyCode attack1Key { get const { return KeyCode(Native::GetInt(gameObject, "HunterPlayerController", index, "attack1Key")); } set { Native::SetInt(gameObject, "HunterPlayerController", index, "attack1Key", int(value)); } }
    KeyCode attack2Key { get const { return KeyCode(Native::GetInt(gameObject, "HunterPlayerController", index, "attack2Key")); } set { Native::SetInt(gameObject, "HunterPlayerController", index, "attack2Key", int(value)); } }
    KeyCode attack3Key { get const { return KeyCode(Native::GetInt(gameObject, "HunterPlayerController", index, "attack3Key")); } set { Native::SetInt(gameObject, "HunterPlayerController", index, "attack3Key", int(value)); } }
    bool useGamePad { get const { return Native::GetBool(gameObject, "HunterPlayerController", index, "useGamePad"); } set { Native::SetBool(gameObject, "HunterPlayerController", index, "useGamePad", value); } }
    float simultaneousWindow { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "simultaneousWindow"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "simultaneousWindow", value); } }
    float inputBuffer { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "inputBuffer"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "inputBuffer", value); } }
    float moveSpeed { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "moveSpeed"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "moveSpeed", value); } }
    float gravity { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "gravity"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "gravity", value); } }
    Vector3 bodyHalfExtents { get const { return Native::GetVector3(gameObject, "HunterPlayerController", index, "bodyHalfExtents"); } set { Native::SetVector3(gameObject, "HunterPlayerController", index, "bodyHalfExtents", value); } }
    bool useSceneColliders { get const { return Native::GetBool(gameObject, "HunterPlayerController", index, "useSceneColliders"); } set { Native::SetBool(gameObject, "HunterPlayerController", index, "useSceneColliders", value); } }
    float rollDistance { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "rollDistance"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "rollDistance", value); } }
    float rollDuration { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "rollDuration"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "rollDuration", value); } }
    float helmLeapSpeed { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "helmLeapSpeed"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "helmLeapSpeed", value); } }
    float evadeLead { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "evadeLead"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "evadeLead", value); } }
    float stageMinX { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "stageMinX"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "stageMinX", value); } }
    float stageMaxX { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "stageMaxX"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "stageMaxX", value); } }
    float knockbackSpeed { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "knockbackSpeed"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "knockbackSpeed", value); } }
    float knockbackUp { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "knockbackUp"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "knockbackUp", value); } }
    float knockDownTime { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "knockDownTime"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "knockDownTime", value); } }
    float maxStamina { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "maxStamina"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "maxStamina", value); } }
    float rollStaminaCost { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "rollStaminaCost"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "rollStaminaCost", value); } }
    float staminaRegen { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "staminaRegen"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "staminaRegen", value); } }
    float staminaRegenDelay { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "staminaRegenDelay"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "staminaRegenDelay", value); } }
    float attackSpeed { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "attackSpeed"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "attackSpeed", value); } }
    float attackScale { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "attackScale"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "attackScale", value); } }
    float enhancedDamageScale { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "enhancedDamageScale"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "enhancedDamageScale", value); } }
    float enhancedDuration { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "enhancedDuration"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "enhancedDuration", value); } }
    float startGauge { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "startGauge"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "startGauge", value); } }
    float verticalStepForward { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "verticalStepForward"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "verticalStepForward", value); } }
    float verticalStepNeutral { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "verticalStepNeutral"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "verticalStepNeutral", value); } }
    float drinkDuration { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "drinkDuration"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "drinkDuration", value); } }
    float drinkMoveScale { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "drinkMoveScale"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "drinkMoveScale", value); } }
    float potionScale { get const { return Native::GetFloat(gameObject, "HunterPlayerController", index, "potionScale"); } set { Native::SetFloat(gameObject, "HunterPlayerController", index, "potionScale", value); } }
    string comboGuideEvent { get const { return Native::GetString(gameObject, "HunterPlayerController", index, "comboGuideEvent"); } set { Native::SetString(gameObject, "HunterPlayerController", index, "comboGuideEvent", value); } }
}
