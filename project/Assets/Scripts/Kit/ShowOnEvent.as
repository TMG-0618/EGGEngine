// ============================================================================
//  ShowOnEvent.as : イベントが届いたら、target を表示する / 隠す
//  ・例 : Game.Over で「GAME OVER」の文字を出す、Item.Key で扉を消す
//  ・target を空にすると、このオブジェクトの子を全部切り替える
//    (このコンポーネントは隠したオブジェクトでは動かないので、表示を切り替える物とは別のオブジェクトに付ける)
// ============================================================================
class ShowOnEvent : Component {
    string eventName = "Game.Over";
    GameObject target;
    bool show = true;                           // オン = 表示する / オフ = 隠す
    bool hideOnStart = true;                    // 始めに反対の状態にしておく

    void Start() {
        if (hideOnStart) Apply(!show);
    }

    void OnEvent(const string &in name, GameObject sender) {
        if (name == eventName) Apply(show);
    }

    private void Apply(bool visible) {
        if (target) {
            target.SetActive(visible);
            return;
        }
        array<GameObject>@ children = gameObject.GetChildren();
        for (uint i = 0; i < children.length(); ++i) children[i].SetActive(visible);
    }
}
