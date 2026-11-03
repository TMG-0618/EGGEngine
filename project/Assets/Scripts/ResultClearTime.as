// ============================================================================
//  ResultClearTime.as : リザルトにクリアタイムを出す (表示する UIText と同じオブジェクトに付ける)
//
//  ・Quest::lastClearSeconds (ボス戦でクリアしたときにかかった時間。QuestTimer.as) を "<timeEvent>:<分'秒"小数2桁>" で出す
//    例) 12'34"56 。UIText の bindEvent に timeEvent、bindFormat に "CLEAR TIME  {0}" などを入れる
//  ・記録が無いとき (リザルトだけを直接遊んだときなど) は "--'--"--"
//  ・UIText が先に準備できているように、最初の Update で 1 回だけ出す
// ============================================================================
class ResultClearTime : Component {
    string timeEvent = "Result.ClearTime";

    private bool shown;

    void Start() {
        shown = false;
    }

    void Update() {
        if (shown) return;
        shown = true;
        RaiseEvent(timeEvent + ":" + Format(Quest::lastClearSeconds));
    }

    private string Format(float seconds) {
        if (seconds < 0.0f) return "--'--\"--";
        int centi = int(seconds * 100.0f);
        int minutes = centi / 6000;
        int secs = (centi / 100) % 60;
        int hundredths = centi % 100;
        return formatInt(minutes, "0", 2) + "'" + formatInt(secs, "0", 2) + "\"" + formatInt(hundredths, "0", 2);
    }
}
