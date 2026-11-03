// ============================================================================
//  PressToStart.as : キー / ボタンを押したら次のシーンへ (タイトル画面・リザルト画面)
//  ・blinkTarget を選ぶと、そのオブジェクト (「PRESS START」の文字など) を点滅させる
// ============================================================================
class PressToStart : Component {
    string nextScene = "";
    string transition = "";
    KeyCode key = KeyCode::Return;
    KeyCode key2 = KeyCode::Space;
    GamePadButton button = GamePadButton::A;
    GamePadButton button2 = GamePadButton::Start;
    GameObject blinkTarget;
    float blinkInterval = 0.5f;
    [Asset(".wav;.mp3;.ogg")] string decideSound = "";

    private float time;
    private bool pressed;

    void Update() {
        time += Time::deltaTime;
        if (blinkTarget) blinkTarget.SetActive(pressed ? int(time * 10.0f) % 2 == 0 : int(time / Mathf::Max(blinkInterval, 0.05f)) % 2 == 0);
        if (pressed || nextScene == "") return;
        if (Input::GetKeyDown(key) || Input::GetKeyDown(key2) || Input::GetButtonDown(button) || Input::GetButtonDown(button2)) {
            pressed = true;
            if (decideSound != "") Audio::Play(decideSound);
            SceneManager::LoadScene(nextScene, transition);
        }
    }
}
