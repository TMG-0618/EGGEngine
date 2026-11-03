// ============================================================================
//  Goal.as : ゴール。targetTag の相手が触れたら clearEvent (Game.Clear) を出す
//  ・nextScene を入れると、delay 秒後にそのシーンへ (GameRules を置いているなら空でよい)
// ============================================================================
class Goal : Component {
    string targetTag = "Player";
    string clearEvent = "Game.Clear";
    string nextScene = "";
    string transition = "";
    float delay = 1.0f;
    [Asset(".wav;.mp3;.ogg")] string goalSound = "";

    private bool reached;
    private float timer;

    void OnTriggerEnter(GameObject other) { Reach(other); }
    void OnCollisionEnter(GameObject other) { Reach(other); }

    void Update() {
        if (!reached || nextScene == "") return;
        timer -= Time::deltaTime;
        if (timer <= 0.0f) {
            SceneManager::LoadScene(nextScene, transition);
            nextScene = "";
        }
    }

    private void Reach(GameObject other) {
        if (reached || (targetTag != "" && !other.CompareTag(targetTag))) return;
        reached = true;
        timer = delay;
        if (goalSound != "") Audio::Play(goalSound);
        if (clearEvent != "") RaiseEvent(clearEvent);
    }
}
