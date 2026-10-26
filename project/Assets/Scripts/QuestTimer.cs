using EGGEngine;

// ============================================================================
//  QuestTimer.cs : クエストの制限時間と時計 (HUD の Timer に付ける)
//
//  ・時計の針 (hand) は、本物の時計の長い針と同じように実際の時間で回る (clockMinutes 分で 1 周)
//  ・制限時間の印 (limitMarker) は、制限時間のところを指す。初期値は 30 分 / 1 周 60 分なので真下 (下の黄色い ●)
//  ・針が印に届いたら (制限時間になったら) "<timeUpEvent>" を出す。failScene を入れると、そのシーンへ切り替える
//  ・残り時間は "<remainEvent>:<分:秒>" で 1 秒ごとに出す (UIText の bindEvent に入れると表示できる。使わなければ空のまま)
//  ・clearEvent (クエストクリア) が届いたら止まり、かかった時間を LastClearSeconds に残す (リザルトの ResultClearTime が表示する)
//    stopEvent (クエスト終了。失敗も含む) が届いたら止まるだけ
// ============================================================================
public class QuestTimer : Component
{
    public float timeLimitMinutes = 30.0f;          // 制限時間 (分)
    public float clockMinutes = 60.0f;              // 針が 1 周する時間 (分)
    public GameObject hand;                         // 回る針 (白い矢印)
    public GameObject limitMarker;                  // 制限時間を指す印 (オレンジ)
    public string timeUpEvent = "Quest.TimeUp";
    public string remainEvent = "";
    public string failScene = "";                   // 時間切れで切り替えるシーン (空なら切り替えない)
    public string clearEvent = "Quest.Clear";       // クリアしたときのイベント (QuestEndDirector が出す)
    public string stopEvent = "Quest.End";          // 終わったとき (クリア・失敗どちらも) のイベント

    // 最後にクリアしたときのかかった時間 (秒)。まだクリアしていなければ -1。シーンを切り替えても残る
    public static float LastClearSeconds = -1.0f;

    private float elapsed;
    private bool timeUp;
    private bool stopped;
    private int lastShownSecond = -1;

    void Start()
    {
        elapsed = 0.0f;
        timeUp = false;
        stopped = false;
        // 制限時間の印 : 12 時の向きから、制限時間の分だけ時計回りに回す
        if (limitMarker) limitMarker.transform.eulerAngles = new Vector3(0.0f, 0.0f, MinutesToAngle(timeLimitMinutes));
        UpdateHand();
    }

    void Update()
    {
        if (timeUp || stopped) return;
        elapsed += Time.deltaTime;
        UpdateHand();

        float limit = timeLimitMinutes * 60.0f;
        if (!string.IsNullOrEmpty(remainEvent))
        {
            int remain = (int)Mathf.Max(0.0f, limit - elapsed);
            if (remain != lastShownSecond)
            {
                lastShownSecond = remain;
                RaiseEvent($"{remainEvent}:{remain / 60}:{remain % 60:00}");
            }
        }
        if (elapsed >= limit)
        {
            timeUp = true;
            RaiseEvent(timeUpEvent);
            if (!string.IsNullOrEmpty(failScene)) SceneManager.LoadScene(failScene);
        }
    }

    void OnEvent(string name, GameObject sender)
    {
        if (stopped) return;
        if (name == clearEvent)
        {
            stopped = true;
            LastClearSeconds = elapsed;
        }
        else if (name == stopEvent)
        {
            stopped = true;
        }
    }

    // 針 : 経過した時間の分だけ、12 時の向きから時計回りに回す (止まらず滑らかに動く)
    private void UpdateHand()
    {
        if (hand) hand.transform.eulerAngles = new Vector3(0.0f, 0.0f, MinutesToAngle(elapsed / 60.0f));
    }

    // 分 → 角度 (度。UI の Z 回転は時計回りが +)
    private float MinutesToAngle(float minutes)
    {
        return minutes / Mathf.Max(clockMinutes, 0.01f) * 360.0f;
    }
}
