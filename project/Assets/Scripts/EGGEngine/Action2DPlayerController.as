// ============================================================
// Action2DPlayerController.as : エンジン (C++) の Action2DPlayerController コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Action2DPlayerController.as"
//   Action2DPlayerController c(gameObject);          // このオブジェクトの Action2DPlayerController (同じ物が 2 つ以上なら Action2DPlayerController c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Action2DPlayerController {
    GameObject gameObject;
    int index = 0;

    Action2DPlayerController() {}
    Action2DPlayerController(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Action2DPlayerController", index); } }

    // ---- 値 ----
    float moveSpeed { get const { return Native::GetFloat(gameObject, "Action2DPlayerController", index, "moveSpeed"); } set { Native::SetFloat(gameObject, "Action2DPlayerController", index, "moveSpeed", value); } }
    float depthSpeed { get const { return Native::GetFloat(gameObject, "Action2DPlayerController", index, "depthSpeed"); } set { Native::SetFloat(gameObject, "Action2DPlayerController", index, "depthSpeed", value); } }
    float gravity { get const { return Native::GetFloat(gameObject, "Action2DPlayerController", index, "gravity"); } set { Native::SetFloat(gameObject, "Action2DPlayerController", index, "gravity", value); } }
    float jumpSpeed { get const { return Native::GetFloat(gameObject, "Action2DPlayerController", index, "jumpSpeed"); } set { Native::SetFloat(gameObject, "Action2DPlayerController", index, "jumpSpeed", value); } }
    Vector3 bodyHalfExtents { get const { return Native::GetVector3(gameObject, "Action2DPlayerController", index, "bodyHalfExtents"); } set { Native::SetVector3(gameObject, "Action2DPlayerController", index, "bodyHalfExtents", value); } }
    KeyCode leftKey { get const { return KeyCode(Native::GetInt(gameObject, "Action2DPlayerController", index, "leftKey")); } set { Native::SetInt(gameObject, "Action2DPlayerController", index, "leftKey", int(value)); } }
    KeyCode rightKey { get const { return KeyCode(Native::GetInt(gameObject, "Action2DPlayerController", index, "rightKey")); } set { Native::SetInt(gameObject, "Action2DPlayerController", index, "rightKey", int(value)); } }
    KeyCode nearKey { get const { return KeyCode(Native::GetInt(gameObject, "Action2DPlayerController", index, "nearKey")); } set { Native::SetInt(gameObject, "Action2DPlayerController", index, "nearKey", int(value)); } }
    KeyCode farKey { get const { return KeyCode(Native::GetInt(gameObject, "Action2DPlayerController", index, "farKey")); } set { Native::SetInt(gameObject, "Action2DPlayerController", index, "farKey", int(value)); } }
    KeyCode jumpKey { get const { return KeyCode(Native::GetInt(gameObject, "Action2DPlayerController", index, "jumpKey")); } set { Native::SetInt(gameObject, "Action2DPlayerController", index, "jumpKey", int(value)); } }
    KeyCode attackKey { get const { return KeyCode(Native::GetInt(gameObject, "Action2DPlayerController", index, "attackKey")); } set { Native::SetInt(gameObject, "Action2DPlayerController", index, "attackKey", int(value)); } }
    bool useGamePad { get const { return Native::GetBool(gameObject, "Action2DPlayerController", index, "useGamePad"); } set { Native::SetBool(gameObject, "Action2DPlayerController", index, "useGamePad", value); } }
    bool lockX { get const { return Native::GetBool(gameObject, "Action2DPlayerController", index, "lockX"); } set { Native::SetBool(gameObject, "Action2DPlayerController", index, "lockX", value); } }
    bool lockY { get const { return Native::GetBool(gameObject, "Action2DPlayerController", index, "lockY"); } set { Native::SetBool(gameObject, "Action2DPlayerController", index, "lockY", value); } }
    bool lockZ { get const { return Native::GetBool(gameObject, "Action2DPlayerController", index, "lockZ"); } set { Native::SetBool(gameObject, "Action2DPlayerController", index, "lockZ", value); } }
    bool useTileCollision { get const { return Native::GetBool(gameObject, "Action2DPlayerController", index, "useTileCollision"); } set { Native::SetBool(gameObject, "Action2DPlayerController", index, "useTileCollision", value); } }
    bool useSceneColliders { get const { return Native::GetBool(gameObject, "Action2DPlayerController", index, "useSceneColliders"); } set { Native::SetBool(gameObject, "Action2DPlayerController", index, "useSceneColliders", value); } }
    string jumpGamePadButton { get const { return Native::GetString(gameObject, "Action2DPlayerController", index, "jumpGamePadButton"); } set { Native::SetString(gameObject, "Action2DPlayerController", index, "jumpGamePadButton", value); } }
    string attackGamePadButton { get const { return Native::GetString(gameObject, "Action2DPlayerController", index, "attackGamePadButton"); } set { Native::SetString(gameObject, "Action2DPlayerController", index, "attackGamePadButton", value); } }
    GameObject attackHitbox { get const { return Native::GetObject(gameObject, "Action2DPlayerController", index, "attackHitbox"); } set { Native::SetObject(gameObject, "Action2DPlayerController", index, "attackHitbox", value); } }
    Vector3 attackOffset { get const { return Native::GetVector3(gameObject, "Action2DPlayerController", index, "attackOffset"); } set { Native::SetVector3(gameObject, "Action2DPlayerController", index, "attackOffset", value); } }
    float attackDuration { get const { return Native::GetFloat(gameObject, "Action2DPlayerController", index, "attackDuration"); } set { Native::SetFloat(gameObject, "Action2DPlayerController", index, "attackDuration", value); } }
    float attackCooldown { get const { return Native::GetFloat(gameObject, "Action2DPlayerController", index, "attackCooldown"); } set { Native::SetFloat(gameObject, "Action2DPlayerController", index, "attackCooldown", value); } }
}
