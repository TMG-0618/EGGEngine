// ============================================================
// PlayerController.as : エンジン (C++) の PlayerController コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/PlayerController.as"
//   PlayerController c(gameObject);          // このオブジェクトの PlayerController (同じ物が 2 つ以上なら PlayerController c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class PlayerController {
    GameObject gameObject;
    int index = 0;

    PlayerController() {}
    PlayerController(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "PlayerController", index); } }

    // ---- 値 ----
    float moveSpeed { get const { return Native::GetFloat(gameObject, "PlayerController", index, "moveSpeed"); } set { Native::SetFloat(gameObject, "PlayerController", index, "moveSpeed", value); } }
    bool moveOnXZ { get const { return Native::GetBool(gameObject, "PlayerController", index, "moveOnXZ"); } set { Native::SetBool(gameObject, "PlayerController", index, "moveOnXZ", value); } }
    bool useGamePad { get const { return Native::GetBool(gameObject, "PlayerController", index, "useGamePad"); } set { Native::SetBool(gameObject, "PlayerController", index, "useGamePad", value); } }
    KeyCode keyUp { get const { return KeyCode(Native::GetInt(gameObject, "PlayerController", index, "keyUp")); } set { Native::SetInt(gameObject, "PlayerController", index, "keyUp", int(value)); } }
    KeyCode keyDown { get const { return KeyCode(Native::GetInt(gameObject, "PlayerController", index, "keyDown")); } set { Native::SetInt(gameObject, "PlayerController", index, "keyDown", int(value)); } }
    KeyCode keyLeft { get const { return KeyCode(Native::GetInt(gameObject, "PlayerController", index, "keyLeft")); } set { Native::SetInt(gameObject, "PlayerController", index, "keyLeft", int(value)); } }
    KeyCode keyRight { get const { return KeyCode(Native::GetInt(gameObject, "PlayerController", index, "keyRight")); } set { Native::SetInt(gameObject, "PlayerController", index, "keyRight", int(value)); } }
}
