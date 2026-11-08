// ============================================================
// PlaySound.as : エンジン (C++) の PlaySound コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/PlaySound.as"
//   PlaySound c(gameObject);          // このオブジェクトの PlaySound (同じ物が 2 つ以上なら PlaySound c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class PlaySound {
    GameObject gameObject;
    int index = 0;

    PlaySound() {}
    PlaySound(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "PlaySound", index); } }

    // 動かす (KeyInput がボタンで動かすのと同じ。value は強さ -1〜1。TransformAnimation は 1 で再生、-1 で停止)
    bool Execute(float value = 1.0f) const {
        return gameObject.ExecuteAction(index == 0 ? "PlaySound" : "PlaySound#" + (index + 1), value);
    }

    // ---- 値 ----
    string clip { get const { return Native::GetString(gameObject, "PlaySound", index, "clip"); } set { Native::SetString(gameObject, "PlaySound", index, "clip", value); } }
    string tag { get const { return Native::GetString(gameObject, "PlaySound", index, "tag"); } set { Native::SetString(gameObject, "PlaySound", index, "tag", value); } }
    bool loop { get const { return Native::GetBool(gameObject, "PlaySound", index, "loop"); } set { Native::SetBool(gameObject, "PlaySound", index, "loop", value); } }
    float volume { get const { return Native::GetFloat(gameObject, "PlaySound", index, "volume"); } set { Native::SetFloat(gameObject, "PlaySound", index, "volume", value); } }
    float pitch { get const { return Native::GetFloat(gameObject, "PlaySound", index, "pitch"); } set { Native::SetFloat(gameObject, "PlaySound", index, "pitch", value); } }
    float randomPitch { get const { return Native::GetFloat(gameObject, "PlaySound", index, "randomPitch"); } set { Native::SetFloat(gameObject, "PlaySound", index, "randomPitch", value); } }
    float fadeIn { get const { return Native::GetFloat(gameObject, "PlaySound", index, "fadeIn"); } set { Native::SetFloat(gameObject, "PlaySound", index, "fadeIn", value); } }
    string ifPlaying { get const { return Native::GetString(gameObject, "PlaySound", index, "ifPlaying"); } set { Native::SetString(gameObject, "PlaySound", index, "ifPlaying", value); } }
    bool keepOnSceneChange { get const { return Native::GetBool(gameObject, "PlaySound", index, "keepOnSceneChange"); } set { Native::SetBool(gameObject, "PlaySound", index, "keepOnSceneChange", value); } }
    bool ignorePause { get const { return Native::GetBool(gameObject, "PlaySound", index, "ignorePause"); } set { Native::SetBool(gameObject, "PlaySound", index, "ignorePause", value); } }
    bool stopOnDestroy { get const { return Native::GetBool(gameObject, "PlaySound", index, "stopOnDestroy"); } set { Native::SetBool(gameObject, "PlaySound", index, "stopOnDestroy", value); } }
    string when { get const { return Native::GetString(gameObject, "PlaySound", index, "when"); } set { Native::SetString(gameObject, "PlaySound", index, "when", value); } }
    string event { get const { return Native::GetString(gameObject, "PlaySound", index, "event"); } set { Native::SetString(gameObject, "PlaySound", index, "event", value); } }
    string eventFrom { get const { return Native::GetString(gameObject, "PlaySound", index, "eventFrom"); } set { Native::SetString(gameObject, "PlaySound", index, "eventFrom", value); } }
    string otherTag { get const { return Native::GetString(gameObject, "PlaySound", index, "otherTag"); } set { Native::SetString(gameObject, "PlaySound", index, "otherTag", value); } }
    float delay { get const { return Native::GetFloat(gameObject, "PlaySound", index, "delay"); } set { Native::SetFloat(gameObject, "PlaySound", index, "delay", value); } }
    bool preview { get const { return Native::GetBool(gameObject, "PlaySound", index, "preview"); } set { Native::SetBool(gameObject, "PlaySound", index, "preview", value); } }
    bool stopPreview { get const { return Native::GetBool(gameObject, "PlaySound", index, "stopPreview"); } set { Native::SetBool(gameObject, "PlaySound", index, "stopPreview", value); } }
}
