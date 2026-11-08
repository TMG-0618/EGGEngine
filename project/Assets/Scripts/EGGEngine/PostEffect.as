// ============================================================
// PostEffect.as : エンジン (C++) の PostEffect コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/PostEffect.as"
//   PostEffect c(gameObject);          // このオブジェクトの PostEffect (同じ物が 2 つ以上なら PostEffect c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class PostEffect {
    GameObject gameObject;
    int index = 0;

    PostEffect() {}
    PostEffect(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "PostEffect", index); } }

    // ---- 値 ----
    bool enabled { get const { return Native::GetBool(gameObject, "PostEffect", index, "enabled"); } set { Native::SetBool(gameObject, "PostEffect", index, "enabled", value); } }
    string graph { get const { return Native::GetString(gameObject, "PostEffect", index, "graph"); } set { Native::SetString(gameObject, "PostEffect", index, "graph", value); } }
    string scope { get const { return Native::GetString(gameObject, "PostEffect", index, "scope"); } set { Native::SetString(gameObject, "PostEffect", index, "scope", value); } }
    bool includeChildren { get const { return Native::GetBool(gameObject, "PostEffect", index, "includeChildren"); } set { Native::SetBool(gameObject, "PostEffect", index, "includeChildren", value); } }
    float intensity { get const { return Native::GetFloat(gameObject, "PostEffect", index, "intensity"); } set { Native::SetFloat(gameObject, "PostEffect", index, "intensity", value); } }
    int order { get const { return Native::GetInt(gameObject, "PostEffect", index, "order"); } set { Native::SetInt(gameObject, "PostEffect", index, "order", value); } }
    float paramA { get const { return Native::GetFloat(gameObject, "PostEffect", index, "paramA"); } set { Native::SetFloat(gameObject, "PostEffect", index, "paramA", value); } }
    float paramB { get const { return Native::GetFloat(gameObject, "PostEffect", index, "paramB"); } set { Native::SetFloat(gameObject, "PostEffect", index, "paramB", value); } }
    float paramC { get const { return Native::GetFloat(gameObject, "PostEffect", index, "paramC"); } set { Native::SetFloat(gameObject, "PostEffect", index, "paramC", value); } }
    float paramD { get const { return Native::GetFloat(gameObject, "PostEffect", index, "paramD"); } set { Native::SetFloat(gameObject, "PostEffect", index, "paramD", value); } }
}
