using EGGEngine;

// ============================================================================
//  HunterLockOn.cs : ターゲットモンスターのアイコンとロックオン (HUD の TargetIcon に付ける)
//
//  ・lockKey (キーボード) / パッドの LT (左トリガー。モンハンの ZL) で、ロックオンする / 解除する
//      → "Hunter.LockOn:<target の番号>" (解除は 0) を出す。HunterPlayerController (C++) が相手の方を向き、
//        相手に照準 (lockMarker) を重ねる
//      ← "Hunter.LockLost" : 相手が倒れた / 消えた → 解除
//  ・ロックオン中はアイコンの上の照準 (reticle) を出して、ゆっくり回す
//  ・相手がいなくなったらアイコンを暗くする (deadCover)
// ============================================================================
public class HunterLockOn : Component
{
    public GameObject target;                       // ロックオンする相手 (ボス / 訓練場の的)
    public GameObject reticle;                      // アイコンに重ねる照準 (ロックオン中だけ出す)
    public GameObject deadCover;                    // 相手がいないときに出す (アイコンを暗くする)
    public KeyCode lockKey = KeyCode.Q;             // キーボードのキー (パッドは LT)
    public float spinSpeed = 30.0f;                 // 照準の回る速さ (度 / 秒)

    private bool locked;
    private bool triggerWasDown;
    private float time;
    private Vector3 reticleScale = Vector3.one;

    void Start()
    {
        if (reticle)
        {
            reticleScale = reticle.transform.localScale;
            reticle.SetActive(false);
        }
        if (deadCover) deadCover.SetActive(false);
    }

    void Update()
    {
        bool alive = target && target.activeInHierarchy;
        if (deadCover) deadCover.SetActive(!alive);

        bool triggerDown = Input.leftTrigger > 0.5f;
        bool pressed = Input.GetKeyDown(lockKey) || (triggerDown && !triggerWasDown);
        triggerWasDown = triggerDown;

        if (pressed)
        {
            if (locked) SetLocked(false);
            else if (alive) SetLocked(true);
        }
        if (locked && !alive) SetLocked(false);

        // 照準 : ロックオンした瞬間は大きく出て縮み、あとはゆっくり回る
        if (locked && reticle)
        {
            time += Time.deltaTime;
            float intro = 1.0f + 0.6f * Mathf.Max(0.0f, 1.0f - time / 0.15f);
            reticle.transform.localScale = new Vector3(reticleScale.x * intro, reticleScale.y * intro, reticleScale.z);
            reticle.transform.eulerAngles = new Vector3(0.0f, 0.0f, time * spinSpeed);
        }
    }

    void OnEvent(string eventName, GameObject sender)
    {
        if (eventName == "Hunter.LockLost" && locked)
        {
            locked = false;
            if (reticle) reticle.SetActive(false);
        }
    }

    private void SetLocked(bool value)
    {
        locked = value;
        time = 0.0f;
        if (reticle) reticle.SetActive(value);
        RaiseEvent("Hunter.LockOn:" + (value && target ? target.instanceId : 0u));
    }
}
