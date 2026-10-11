using EGGEngine;

// ============================================================================
//  test.cs : C# コンポーネントの書き方サンプル(プレイヤーっぽい動き)
//
//  このファイルは「よく使う書き方の見本集」です。コピーして自分のコンポーネントを作るときの参考にしてください。
//  オブジェクトに付ける : Inspector の Add Component → "test  (C#)"
//  新しく作る           : Inspector の Add Component → "+ New C# Component..."
//
//  ■ 基本のルール
//    ・クラス名 = コンポーネント名 = ファイル名(test.cs なら class test)。Component を継承する
//    ・下のメソッドは、書いておけばエンジンが呼んでくれる(private でよい / 要らないものは書かなくてよい)
//        Start()          … Play 開始時に1回
//        Update()         … 毎フレーム
//        LateUpdate()     … 全員の Update が終わった後(カメラの追従など)
//        OnTriggerEnter(GameObject other)   / OnTriggerExit(...)    … Is Trigger のコライダーに入った / 出た
//        OnCollisionEnter(GameObject other) / OnCollisionExit(...)  … 普通のコライダー同士がぶつかった / 離れた
//        OnEvent(string name, GameObject sender) … 誰かが RaiseEvent したとき
//        OnDestroy()      … 消されたとき / Play を止めたとき
//    ・保存すると自動でコンパイルされる。エラーと Debug.Log は Console ウィンドウに出る
//    ・Play 中に保存した変更は、Stop した後に反映される
//    ・スクリプトの中で例外が起きても止まらない(Console に赤字で出て、そのメソッドだけ中断される)
// ============================================================================
public class test : Component
{
    // ------------------------------------------------------------------------
    // ■ Inspector に出す値
    //   public なフィールドは Inspector に表示され、シーンファイルに保存される。
    //   使える型: float, int, bool, string, Vector3, Color, KeyCode, GameObject
    //   (コードに書いた値は「初期値」。Inspector で変えた値のほうが優先される)
    // ------------------------------------------------------------------------
    public float moveSpeed = 5.0f;          // 1秒あたりの移動量
    public bool moveOnXZ = true;            // true: 地面の上(X-Z平面)を歩く / false: 横スクロール(X-Y平面)
    public float jumpPower = 6.0f;
    public float gravity = 20.0f;

    public KeyCode jumpKey = KeyCode.Space; // キーも Inspector で選べる
    public KeyCode shootKey = KeyCode.J;

    public GameObject bulletSource;         // Inspector でシーン内のオブジェクトを選ぶ(弾の元になるオブジェクト)
    public float shootInterval = 0.3f;      // 連射の間隔(秒)

    public int maxHp = 3;
    public float invincibleTime = 1.0f;     // ダメージを受けた後の無敵時間(秒)
    public string nextSceneName = "";       // HP が 0 になったら切り替えるシーン(空なら切り替えない)

    // private でも [SerializeField] を付ければ Inspector に出る
    [SerializeField] private string enemyTag = "Enemy";
    [SerializeField] private string itemTag = "Item";

    // public でも [HideInInspector] を付ければ Inspector に出ない(他のスクリプトからは読める)
    [HideInInspector] public int hp;

    // 普通の private フィールドは Inspector に出ない(実行中の状態を覚えておく用)
    private float velocityY;
    private float groundY;
    private bool isGrounded = true;
    private float shootTimer;
    private float invincibleTimer;
    private bool wasMoving;
    private GameObject cameraObject;

    // ------------------------------------------------------------------------
    // ■ Start : Play 開始時に1回
    // ------------------------------------------------------------------------
    void Start()
    {
        hp = maxHp;
        groundY = transform.position.y;

        // 他のオブジェクトを探す(見つからなければ null)
        cameraObject = GameObject.Find("Camera");           // 名前で探す
        GameObject boss = GameObject.FindWithTag("Boss");   // タグで探す
        if (boss != null) Debug.Log("ボスがいる: " + boss.name);

        // 同じオブジェクトに付いている別の C# コンポーネントを取る
        //   var other = GetComponent<OtherScript>();
        //   if (other != null) other.someValue = 10;

        Debug.Log($"{name} の Start (HP {hp})");               // Console ウィンドウに出る
    }

    // ------------------------------------------------------------------------
    // ■ Update : 毎フレーム
    // ------------------------------------------------------------------------
    void Update()
    {
        float dt = Time.deltaTime;   // 前のフレームからの経過秒。動く量は必ずこれを掛ける(フレームレートに左右されないように)

        UpdateMove(dt);
        UpdateJump(dt);
        UpdateShoot(dt);
        UpdateTimers(dt);
        InputExamples();
    }

    // ---- 移動(キー入力 → 位置を動かす) ----------------------------------
    void UpdateMove(float dt)
    {
        // "Horizontal" / "Vertical" は 矢印キー・WASD・左スティック をまとめて -1〜1 で返す
        float x = Input.GetAxisRaw("Horizontal");
        float y = Input.GetAxisRaw("Vertical");

        Vector3 dir = moveOnXZ ? new Vector3(x, 0.0f, y) : new Vector3(x, y, 0.0f);
        if (dir.magnitude > 1.0f) dir = dir.normalized;     // 斜めが速くならないように

        // 位置を動かす。transform.position はワールド座標(親がいても見た目どおりの位置)
        //   親からの相対で動かしたいときは transform.localPosition / transform.Translate(...)
        transform.position += dir * moveSpeed * dt;

        bool isMoving = dir.sqrMagnitude > 0.0001f;

        // 進む方向を向く(このエンジンの回転は「度」のオイラー角。Y 回転 = 左右の向き)
        if (isMoving && moveOnXZ)
        {
            Vector3 rot = transform.eulerAngles;
            rot.y = Mathf.Atan2(dir.x, dir.z) * Mathf.Rad2Deg;
            transform.eulerAngles = rot;
        }

        // ■ 移動中だけアニメーションを再生する
        //   1. このオブジェクトに TransformAnimation を付ける(playOnStart は OFF、loop は ON)
        //   2. Animation ウィンドウでキーフレームを作る(歩きの揺れなど)
        //   3. 動き始めた瞬間に PlayAnimation、止まった瞬間に StopAnimation
        //   ※ TransformAnimation が2つ以上あるときは "TransformAnimation#2" のように番号で指定する
        if (isMoving && !wasMoving) PlayAnimation("TransformAnimation");
        if (!isMoving && wasMoving) StopAnimation("TransformAnimation");
        wasMoving = isMoving;
    }

    // ---- ジャンプ(簡単な自前の重力) --------------------------------------
    //   ※ 床との当たり判定まで欲しいときは、自前で計算する代わりに
    //     Rigidbody コンポーネント(重力・押し出し)を付けるほうが楽
    void UpdateJump(float dt)
    {
        if (isGrounded && Input.GetKeyDown(jumpKey))   // GetKeyDown : 押した「瞬間」だけ true
        {
            velocityY = jumpPower;
            isGrounded = false;
            RaiseEvent("Jumped");                      // 他のコンポーネントに知らせる(OnEvent で受け取れる)
        }
        if (isGrounded) return;

        velocityY -= gravity * dt;
        Vector3 pos = transform.position;
        pos.y += velocityY * dt;
        if (pos.y <= groundY)                          // 地面に着いた
        {
            pos.y = groundY;
            velocityY = 0.0f;
            isGrounded = true;
        }
        transform.position = pos;
    }

    // ---- 弾を撃つ(オブジェクトの複製) + クールダウン ----------------------
    void UpdateShoot(float dt)
    {
        shootTimer -= dt;
        // GetKey : 押している「間」ずっと true(押しっぱなしで連射)
        if (bulletSource != null && Input.GetKey(shootKey) && shootTimer <= 0.0f)
        {
            shootTimer = shootInterval;
            // bulletSource(と子)をコンポーネントごと複製して、指定した位置に出す
            //   弾の動きは、弾側に付けた C# コンポーネント(Update で前に進む等)に書く
            GameObject bullet = Instantiate(bulletSource, transform.position + Vector3.up * 0.5f);
            if (bullet != null) bullet.SetActive(true);   // 元を非表示にしておいた場合も、複製は表示する
        }
    }

    void UpdateTimers(float dt)
    {
        if (invincibleTimer > 0.0f) invincibleTimer -= dt;
    }

    // ---- 入力のいろいろ(見本。ここでは Debug.Log するだけ) ------------------
    void InputExamples()
    {
        // キーボード
        if (Input.GetKeyDown(KeyCode.E)) Debug.Log("E を押した瞬間");
        if (Input.GetKeyUp(KeyCode.E)) Debug.Log("E を離した瞬間");
        // if (Input.GetKey(KeyCode.LeftShift)) { ダッシュ中… }

        // マウス(0 = 左, 1 = 右, 2 = ホイール)
        if (Input.GetMouseButtonDown(0)) Debug.Log("左クリック");

        // ゲームパッド
        if (Input.gamePadConnected)
        {
            if (Input.GetButtonDown(GamePadButton.A)) Debug.Log("A ボタン");
            Vector2 stick = Input.leftStick;          // -1〜1(少し倒しただけの値も入るので、小さい値は無視するとよい)
            if (stick.magnitude > 0.9f) Debug.Log("スティックを大きく倒している");
            // Input.rightStick, Input.leftTrigger, Input.rightTrigger もある
        }
    }

    // ------------------------------------------------------------------------
    // ■ 当たったとき
    //   準備: Inspector の Colliders で、このオブジェクトと相手の両方にコライダーを付ける
    //     ・どちらかが Is Trigger … 重なったら OnTriggerEnter(すり抜ける。アイテム・ダメージ判定向け)
    //     ・どちらも普通のコライダー … 触れたら OnCollisionEnter(押し出しは Rigidbody を付けたときだけ)
    //   相手の見分け方: other.CompareTag("Enemy") / other.name
    // ------------------------------------------------------------------------
    void OnTriggerEnter(GameObject other)
    {
        if (other.CompareTag(itemTag))
        {
            // アイテムを取った: 相手を消して、イベントで知らせる
            Destroy(other);
            RaiseEvent("ItemTaken");
            return;
        }

        if (other.CompareTag(enemyTag)) TakeDamage(1);
    }

    void OnTriggerExit(GameObject other)
    {
        // 範囲から出た(例: ショップの範囲を出たら UI を閉じる、など)
    }

    void OnCollisionEnter(GameObject other)
    {
        // 壁や床など、すり抜けない物に触れた
        // 例: 天井に頭をぶつけたら上向きの速度を止める
        if (velocityY > 0.0f && other.transform.position.y > transform.position.y) velocityY = 0.0f;
    }

    // ---- 当たった時のリアクション ------------------------------------------
    void TakeDamage(int amount)
    {
        if (invincibleTimer > 0.0f) return;           // 無敵中は無視
        hp -= amount;
        invincibleTimer = invincibleTime;
        Debug.Log($"ダメージ! 残り HP {hp}");

        // ■ 当たった時にアニメーションを呼ぶ
        //   ダメージ用の TransformAnimation を2つ目として付けておき(playOnStart OFF / loop OFF)、
        //   番号付きで再生する(1つ目は上の歩きアニメ)
        PlayAnimation("TransformAnimation#2");

        // ノックバック(見た目の反応): 少し後ろへ下げる
        transform.position -= Forward() * 0.5f;

        // 他のオブジェクト(HP 表示の UI など)に知らせる
        RaiseEvent("PlayerDamaged");

        if (hp <= 0) Die();
    }

    void Die()
    {
        Debug.Log("やられた");
        RaiseEvent("PlayerDead");
        if (!string.IsNullOrEmpty(nextSceneName))
        {
            SceneManager.LoadScene(nextSceneName);    // シーン名(コードのシーン / データシーン)で切り替え。次のフレームで切り替わる
        }
        else
        {
            gameObject.SetActive(false);              // 非表示にする(Update も止まる)。Destroy(gameObject) なら消える
        }
    }

    // 向いている方向(Y 回転から計算)
    Vector3 Forward()
    {
        float yaw = transform.eulerAngles.y * Mathf.Deg2Rad;
        return new Vector3(Mathf.Sin(yaw), 0.0f, Mathf.Cos(yaw));
    }

    // ------------------------------------------------------------------------
    // ■ イベントを受け取る
    //   RaiseEvent("名前") されたものが、シーン中の全コンポーネントに届く。
    //   C++ の TriggerEvent(eventName) や UI ボタンのイベントも同じ仕組みで届く。
    // ------------------------------------------------------------------------
    void OnEvent(string eventName, GameObject sender)
    {
        if (eventName == "Heal")
        {
            hp = Mathf.Min(hp + 1, maxHp);
            Debug.Log($"{sender?.name} から回復してもらった (HP {hp})");
        }
    }

    // ------------------------------------------------------------------------
    // ■ LateUpdate : 全員が動いた後。カメラを追いかけさせるならここ
    //   (C++ の FollowCamera コンポーネントをカメラに付けるだけでもよい)
    // ------------------------------------------------------------------------
    void LateUpdate()
    {
        // if (cameraObject != null) cameraObject.transform.position = transform.position + new Vector3(0, 8, -10);
    }

    void OnDestroy()
    {
        // 後片付けが要るならここに書く
    }

    // ------------------------------------------------------------------------
    // ■ ほかに使えるもの(メモ)
    //   C++ の動作コンポーネントを動かす : ExecuteAction("MoveAction", 1.0f) / ExecuteAction("SwitchCamera")
    //   ゲーム用カメラの切り替え          : SetActiveCamera(1)   (CameraComponent の cameraIndex)
    //   オブジェクトの表示 / 非表示      : someObject.SetActive(false), someObject.activeSelf
    //   拡大縮小                         : transform.localScale = new Vector3(2, 2, 2);
    //   回転させる                        : transform.Rotate(0, 90 * Time.deltaTime, 0);
    //   経過時間                          : Time.time (Play 開始からの秒), Time.frameCount
    //   便利な計算                        : Mathf.Clamp / Lerp / MoveTowards, Vector3.Distance / Lerp / Dot / Cross
    // ------------------------------------------------------------------------
}
