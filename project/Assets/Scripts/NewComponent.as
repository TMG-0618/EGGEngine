// ============================================================
// NewComponent.as
//   外から見える変数は Inspector に出ます (private / protected を付けると出ない)
//   使える API は as.predefined (VSCode の補完) と Kit フォルダのスクリプトを見てください
//   エンジン (C++) の機能は #include で使えます (例 : #include "EGGEngine/UIText.as" / "EGGEngine/All.as")
// ============================================================
class NewComponent : Component {
    float speed = 1.0f;

    // Play 開始時に 1 回
    void Start() {
    }

    // 毎フレーム
    void Update() {
        float dt = Time::deltaTime;
    }
}
