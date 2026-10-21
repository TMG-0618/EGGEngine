using System.Globalization;
using EGGEngine;

// ============================================================================
//  HunterItemPouch.cs : 回復薬 (アイテム欄)
//
//  ・持っている数・使うボタン・回復量はここで決める (HUD の ItemSlot に付ける)
//  ・使う : useKey (キーボード) / パッドの X ボタン
//      → "Hunter.UseItem" を出す。HunterPlayerController (C++) が飲めるか確かめて、飲む動きを始める
//      ← "Hunter.ItemStart"  : 飲み始めた → 1 つ減らす
//      ← "Hunter.ItemBusy"   : 今は飲めない (攻撃中・吹き飛び中など)
//      ← "Hunter.ItemDrink"  : 飲み込んだ → "Player.Heal:<healRatio>" を出して回復する (BossFightPlayerHealth が受け取る)
//      ← "Hunter.ItemEnd" / "Hunter.ItemCancel" : 飲み終わった / 被弾して中断 (中断したら回復しない)
//  ・残りの数は "<countEvent>:<数>" で出す。UIText の bindEvent に countEvent を入れると表示される (TD2_1 の UI テキストの機能)
//  ・0 個になったら emptyCover (アイコンを暗くする UI) を出す
// ============================================================================
public class HunterItemPouch : Component
{
    public int healPotionCount = 5;                 // 最初に持っている回復薬の数
    public float healRatio = 0.333f;                // 1 つで回復する量 (最大体力に対する割合)
    public KeyCode useKey = KeyCode.E;              // キーボードで使うキー (パッドは X ボタン)
    public string countEvent = "HUD.HealPotionCount";
    public GameObject itemIcon;                     // 使ったときに、ぽんと弾ませるアイコン
    public GameObject emptyCover;                   // 0 個のときに出す (アイコンを暗くする)

    private int count;
    private bool waiting;                           // 返事 (ItemStart / ItemBusy) を待っている
    private bool drinking;
    private float bounce;                           // アイコンの弾み (1 → 0)
    private float shake;                            // 使えなかったときの揺れ (1 → 0)
    private Vector3 iconScale = Vector3.one;
    private Vector3 iconPosition;
    private bool announced;

    void Start()
    {
        count = healPotionCount;
        if (itemIcon)
        {
            iconScale = itemIcon.transform.localScale;
            iconPosition = itemIcon.transform.localPosition;
        }
        ShowCount();
    }

    void Update()
    {
        // UI のテキストが先に動き出していなくても表示されるよう、最初のフレームでもう一度知らせる
        if (!announced) { announced = true; ShowCount(); }

        bool pressed = Input.GetKeyDown(useKey) || Input.GetButtonDown(GamePadButton.X);
        if (pressed)
        {
            if (count <= 0 || drinking || waiting) shake = 1.0f;     // 無い / 飲んでいる最中
            else
            {
                waiting = true;
                RaiseEvent("Hunter.UseItem");
            }
        }

        AnimateIcon();
    }

    void OnEvent(string eventName, GameObject sender)
    {
        switch (eventName)
        {
            case "Hunter.ItemStart":
                waiting = false;
                drinking = true;
                count = Mathf.Max(0, count - 1);
                bounce = 1.0f;
                ShowCount();
                break;
            case "Hunter.ItemBusy":
                waiting = false;
                shake = 1.0f;
                break;
            case "Hunter.ItemDrink":
                RaiseEvent("Player.Heal:" + healRatio.ToString(CultureInfo.InvariantCulture));
                break;
            case "Hunter.ItemEnd":
            case "Hunter.ItemCancel":
                drinking = false;
                break;
        }
    }

    // 残りの数を表示に送る / 0 個ならアイコンを暗くする
    private void ShowCount()
    {
        RaiseEvent(countEvent + ":" + count);
        if (emptyCover) emptyCover.SetActive(count <= 0);
    }

    // 使ったら弾む、使えなかったら左右に揺れる
    private void AnimateIcon()
    {
        float dt = Time.deltaTime;
        bounce = Mathf.Max(0.0f, bounce - dt * 3.0f);
        shake = Mathf.Max(0.0f, shake - dt * 4.0f);
        if (!itemIcon) return;
        float pop = 1.0f + 0.25f * Mathf.Sin(bounce * Mathf.PI) * bounce;
        itemIcon.transform.localScale = new Vector3(iconScale.x * pop, iconScale.y * pop, iconScale.z);
        Vector3 position = iconPosition;
        position.x += Mathf.Sin(shake * 40.0f) * 6.0f * shake;
        itemIcon.transform.localPosition = position;
    }
}
