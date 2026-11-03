// ============================================================
// DamagePopup.as : エンジン (C++) の DamagePopup コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/DamagePopup.as"
//   DamagePopup c(gameObject);          // このオブジェクトの DamagePopup (同じ物が 2 つ以上なら DamagePopup c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class DamagePopup {
    GameObject gameObject;
    int index = 0;

    DamagePopup() {}
    DamagePopup(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "DamagePopup", index); } }

    // ---- 値 ----
    float lifetime { get const { return Native::GetFloat(gameObject, "DamagePopup", index, "lifetime"); } set { Native::SetFloat(gameObject, "DamagePopup", index, "lifetime", value); } }
    float rise { get const { return Native::GetFloat(gameObject, "DamagePopup", index, "rise"); } set { Native::SetFloat(gameObject, "DamagePopup", index, "rise", value); } }
    Color normalColor { get const { return Native::GetColor(gameObject, "DamagePopup", index, "normalColor"); } set { Native::SetColor(gameObject, "DamagePopup", index, "normalColor", value); } }
    Color strongColor { get const { return Native::GetColor(gameObject, "DamagePopup", index, "strongColor"); } set { Native::SetColor(gameObject, "DamagePopup", index, "strongColor", value); } }
    float stackStep { get const { return Native::GetFloat(gameObject, "DamagePopup", index, "stackStep"); } set { Native::SetFloat(gameObject, "DamagePopup", index, "stackStep", value); } }
    float stackJitter { get const { return Native::GetFloat(gameObject, "DamagePopup", index, "stackJitter"); } set { Native::SetFloat(gameObject, "DamagePopup", index, "stackJitter", value); } }
}
