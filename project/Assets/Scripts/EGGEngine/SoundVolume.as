// ============================================================
// SoundVolume.as : エンジン (C++) の SoundVolume コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/SoundVolume.as"
//   SoundVolume c(gameObject);          // このオブジェクトの SoundVolume (同じ物が 2 つ以上なら SoundVolume c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class SoundVolume {
    GameObject gameObject;
    int index = 0;

    SoundVolume() {}
    SoundVolume(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "SoundVolume", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "SoundVolume" : "SoundVolume#" + (index + 1), value);
    }

    // ---- 値 ----
    string tag { get const { return Native::GetString(gameObject, "SoundVolume", index, "tag"); } set { Native::SetString(gameObject, "SoundVolume", index, "tag", value); } }
    float volume { get const { return Native::GetFloat(gameObject, "SoundVolume", index, "volume"); } set { Native::SetFloat(gameObject, "SoundVolume", index, "volume", value); } }
    float fadeTime { get const { return Native::GetFloat(gameObject, "SoundVolume", index, "fadeTime"); } set { Native::SetFloat(gameObject, "SoundVolume", index, "fadeTime", value); } }
    string when { get const { return Native::GetString(gameObject, "SoundVolume", index, "when"); } set { Native::SetString(gameObject, "SoundVolume", index, "when", value); } }
    string event { get const { return Native::GetString(gameObject, "SoundVolume", index, "event"); } set { Native::SetString(gameObject, "SoundVolume", index, "event", value); } }
    string eventFrom { get const { return Native::GetString(gameObject, "SoundVolume", index, "eventFrom"); } set { Native::SetString(gameObject, "SoundVolume", index, "eventFrom", value); } }
    string otherTag { get const { return Native::GetString(gameObject, "SoundVolume", index, "otherTag"); } set { Native::SetString(gameObject, "SoundVolume", index, "otherTag", value); } }
    float delay { get const { return Native::GetFloat(gameObject, "SoundVolume", index, "delay"); } set { Native::SetFloat(gameObject, "SoundVolume", index, "delay", value); } }
}
