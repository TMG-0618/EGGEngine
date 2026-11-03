// ============================================================================
//  ScoreManager.as : 点数 (シーンに 1 つ置く。UI のオブジェクトに付けるとよい)
//
//  ・"Score.Add:<点>" のイベントで足す (ItemPickup / Health の scoreValue が出す)
//  ・UI に出す : UIText の値に uiName (Score) / "Score Best" を選ぶ。または bindEvent に scoreEvent を入れる
//  ・targetScore 点になったら targetEvent (Game.Clear) を出す (0 なら出さない)
//  ・点数は Score::current にあるので、別のシーン (リザルト) でも読める
// ============================================================================
namespace Score {
    int current = 0;
    int best = 0;
}

class ScoreManager : Component {
    bool resetOnStart = true;                   // シーンが始まったら 0 に戻す
    string uiName = "Score";
    string scoreEvent = "HUD.Score";
    int targetScore = 0;
    string targetEvent = "Game.Clear";

    private bool reached;
    private bool announced;

    void Start() {
        if (resetOnStart) Score::current = 0;
        Show();
    }

    void Update() {
        // UI のテキストが先に動き出していなくても表示されるよう、最初のフレームでもう一度知らせる
        if (!announced) { announced = true; Show(); }
    }

    void OnEvent(const string &in eventName, GameObject sender) {
        if (eventName.findFirst("Score.Add:") != 0) return;
        Add(parseInt(eventName.substr(10)));
    }

    void Add(int points) {
        Score::current += points;
        if (Score::current > Score::best) Score::best = Score::current;
        Show();
        if (!reached && targetScore > 0 && Score::current >= targetScore) {
            reached = true;
            RaiseEvent(targetEvent);
        }
    }

    private void Show() {
        UI::SetValue(uiName, Score::current);
        UI::SetValue(uiName + " Best", Score::best);
        if (scoreEvent != "") RaiseEvent(scoreEvent + ":" + Score::current);
    }
}
