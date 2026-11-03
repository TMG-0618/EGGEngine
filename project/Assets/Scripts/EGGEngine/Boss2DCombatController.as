// ============================================================
// Boss2DCombatController.as : エンジン (C++) の Boss2DCombatController コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Boss2DCombatController.as"
//   Boss2DCombatController c(gameObject);          // このオブジェクトの Boss2DCombatController (同じ物が 2 つ以上なら Boss2DCombatController c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Boss2DCombatController {
    GameObject gameObject;
    int index = 0;

    Boss2DCombatController() {}
    Boss2DCombatController(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Boss2DCombatController", index); } }

    // ---- 値 ----
    GameObject target { get const { return Native::GetObject(gameObject, "Boss2DCombatController", index, "target"); } set { Native::SetObject(gameObject, "Boss2DCombatController", index, "target", value); } }
    GameObject projectile { get const { return Native::GetObject(gameObject, "Boss2DCombatController", index, "projectile"); } set { Native::SetObject(gameObject, "Boss2DCombatController", index, "projectile", value); } }
    GameObject meleeHitbox { get const { return Native::GetObject(gameObject, "Boss2DCombatController", index, "meleeHitbox"); } set { Native::SetObject(gameObject, "Boss2DCombatController", index, "meleeHitbox", value); } }
    GameObject chargeHitbox { get const { return Native::GetObject(gameObject, "Boss2DCombatController", index, "chargeHitbox"); } set { Native::SetObject(gameObject, "Boss2DCombatController", index, "chargeHitbox", value); } }
    float closeRange { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "closeRange"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "closeRange", value); } }
    float meleeRange { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "meleeRange"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "meleeRange", value); } }
    float meleeApproachRange { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "meleeApproachRange"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "meleeApproachRange", value); } }
    float chargeRange { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "chargeRange"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "chargeRange", value); } }
    float closeSpeed { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "closeSpeed"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "closeSpeed", value); } }
    float farSpeed { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "farSpeed"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "farSpeed", value); } }
    float chargeSpeed { get const { return Native::GetFloat(gameObject, "Boss2DCombatController", index, "chargeSpeed"); } set { Native::SetFloat(gameObject, "Boss2DCombatController", index, "chargeSpeed", value); } }
}
