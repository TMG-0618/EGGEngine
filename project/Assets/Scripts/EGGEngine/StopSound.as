// ============================================================
// StopSound.as : エンジン (C++) の StopSound コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/StopSound.as"
//   StopSound c(gameObject);          // このオブジェクトの StopSound (同じ物が 2 つ以上なら StopSound c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class StopSound {
    GameObject gameObject;
    int index = 0;

    StopSound() {}
    StopSound(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "StopSound", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "StopSound" : "StopSound#" + (index + 1), value);
    }

    // ---- 値 ----
    string tag { get const { return Native::GetString(gameObject, "StopSound", index, "tag"); } set { Native::SetString(gameObject, "StopSound", index, "tag", value); } }
    float fadeOut { get const { return Native::GetFloat(gameObject, "StopSound", index, "fadeOut"); } set { Native::SetFloat(gameObject, "StopSound", index, "fadeOut", value); } }
    string when { get const { return Native::GetString(gameObject, "StopSound", index, "when"); } set { Native::SetString(gameObject, "StopSound", index, "when", value); } }
    string event { get const { return Native::GetString(gameObject, "StopSound", index, "event"); } set { Native::SetString(gameObject, "StopSound", index, "event", value); } }
    string eventFrom { get const { return Native::GetString(gameObject, "StopSound", index, "eventFrom"); } set { Native::SetString(gameObject, "StopSound", index, "eventFrom", value); } }
    string otherTag { get const { return Native::GetString(gameObject, "StopSound", index, "otherTag"); } set { Native::SetString(gameObject, "StopSound", index, "otherTag", value); } }
    float delay { get const { return Native::GetFloat(gameObject, "StopSound", index, "delay"); } set { Native::SetFloat(gameObject, "StopSound", index, "delay", value); } }
}
