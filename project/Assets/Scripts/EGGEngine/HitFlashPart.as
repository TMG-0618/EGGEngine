// ============================================================
// HitFlashPart.as : エンジン (C++) の HitFlashPart コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/HitFlashPart.as"
//   HitFlashPart c(gameObject);          // このオブジェクトの HitFlashPart (同じ物が 2 つ以上なら HitFlashPart c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class HitFlashPart {
    GameObject gameObject;
    int index = 0;

    HitFlashPart() {}
    HitFlashPart(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "HitFlashPart", index); } }

    // ---- 値 ----
    float delay { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "delay"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "delay", value); } }
    float lifetime { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "lifetime"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "lifetime", value); } }
    float startWidth { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "startWidth"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "startWidth", value); } }
    float startHeight { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "startHeight"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "startHeight", value); } }
    float endWidth { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "endWidth"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "endWidth", value); } }
    float endHeight { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "endHeight"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "endHeight", value); } }
    float fadeStart { get const { return Native::GetFloat(gameObject, "HitFlashPart", index, "fadeStart"); } set { Native::SetFloat(gameObject, "HitFlashPart", index, "fadeStart", value); } }
    Color color { get const { return Native::GetColor(gameObject, "HitFlashPart", index, "color"); } set { Native::SetColor(gameObject, "HitFlashPart", index, "color", value); } }
}
