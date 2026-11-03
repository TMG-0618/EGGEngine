// ============================================================================
//  GameRules.as : ゲームの流れ (シーンに 1 つ置く)
//
//  ・gameOverEvent (Game.Over) が届いたら : gameOverUI を出す → delay 秒後に gameOverScene へ (空なら同じシーンをやり直す)
//  ・clearEvent (Game.Clear) が届いたら   : clearUI を出す → delay 秒後に clearScene へ (空なら何もしない)
//  ・timeLimit 秒たったらゲームオーバー (0 なら時間制限なし)。残り時間は UI の値 timeUIName に出す
//  ・bgm : 始まったら流す (終わったら止める)
//  ・プレイヤーの Health の deathEvent に Game.Over、Goal / ScoreManager / Spawner が Game.Clear を出す
// ============================================================================
class GameRules : Component {
    [Header("イベント")]
    string gameOverEvent = "Game.Over";
    string clearEvent = "Game.Clear";

    [Header("終わった後")]
    float delay = 2.0f;
    string gameOverScene = "";                  // 空 = 同じシーンをやり直す
    string clearScene = "";                     // 空 = 何もしない
    string transition = "";
    GameObject gameOverUI;                      // 終わったときに出す (非表示にしておく)
    GameObject clearUI;

    [Header("時間制限")]
    float timeLimit = 0.0f;
    string timeUIName = "Time";

    [Header("音")]
    [Asset(".wav;.mp3;.ogg")] string bgm = "";
    float bgmVolume = 0.6f;
    [Asset(".wav;.mp3;.ogg")] string clearSound = "";
    [Asset(".wav;.mp3;.ogg")] string gameOverSound = "";

    private int state;                          // 0 = 遊んでいる、1 = クリア、2 = ゲームオーバー
    private float timer;
    private float remaining;

    bool isPlaying { get const { return state == 0; } }

    void Start() {
        state = 0;
        remaining = timeLimit;
        if (gameOverUI) gameOverUI.SetActive(false);
        if (clearUI) clearUI.SetActive(false);
        if (bgm != "") Audio::Play(bgm, "BGM", true, bgmVolume, 1.0f, 0.5f);
        ShowTime();
    }

    void Update() {
        float dt = Time::deltaTime;
        if (state == 0) {
            if (timeLimit > 0.0f) {
                remaining -= dt;
                ShowTime();
                if (remaining <= 0.0f) RaiseEvent(gameOverEvent);
            }
            return;
        }
        timer -= dt;
        if (timer > 0.0f) return;
        string scene = state == 1 ? clearScene : gameOverScene;
        if (state == 2 && scene == "") SceneManager::ReloadScene(transition);
        else if (scene != "") SceneManager::LoadScene(scene, transition);
        timer = 1e9f;                           // 1 回だけ
    }

    void OnEvent(const string &in eventName, GameObject sender) {
        if (state != 0) return;
        if (eventName == clearEvent) Finish(1);
        else if (eventName == gameOverEvent) Finish(2);
    }

    private void Finish(int result) {
        state = result;
        timer = delay;
        if (bgm != "") Audio::Stop("BGM", 0.5f);
        if (result == 1) {
            if (clearUI) clearUI.SetActive(true);
            if (clearSound != "") Audio::Play(clearSound);
        } else {
            if (gameOverUI) gameOverUI.SetActive(true);
            if (gameOverSound != "") Audio::Play(gameOverSound);
        }
    }

    private void ShowTime() {
        if (timeLimit > 0.0f && timeUIName != "") UI::SetValue(timeUIName, Mathf::Max(0, Mathf::CeilToInt(remaining)));
    }
}
