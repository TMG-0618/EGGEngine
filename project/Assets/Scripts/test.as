// ============================================================================
//  test.as : スクリプトのコンポーネントの書き方サンプル (プレイヤーっぽい動き)
//
//  このファイルは「よく使う書き方の見本集」です。コピーして自分のコンポーネントを作るときの参考にしてください。
//  そのまま使える部品は Kit フォルダ (Health / PlayerMove3D / Spawner など) にあります。
//  オブジェクトに付ける : Inspector の Add Component → "test  (Script)"
//  新しく作る           : Inspector の Add Component → "+ New Script Component..."
//
//  ■ 言語は AngelScript (書き方は C++ とほぼ同じ)
//    ・クラス名 = コンポーネント名 (ファイル名は何でもよいが、同じにしておくと探しやすい)。Component を継承する
//    ・下のメソッドは、書いておけばエンジンが呼んでくれる (要らないものは書かなくてよい)
//        Start()          … Play 開始時に 1 回
//        Update()         … 毎フレーム (Update(float dt) と書くと経過秒が dt に入る)
//        LateUpdate()     … 全員の Update が終わった後 (カメラの追従など)
//        OnTriggerEnter(GameObject other)   / OnTriggerExit(...)    … Is Trigger のコライダーに入った / 出た
//        OnCollisionEnter(GameObject other) / OnCollisionExit(...)  … 普通のコライダー同士がぶつかった / 離れた
//        OnEvent(const string &in name, GameObject sender) … 誰かが RaiseEvent したとき
//        OnDestroy()      … 消されたとき / Play を止めたとき
//    ・保存すると自動でコンパイルされる (すぐ終わる)。エラーと Debug::Log は Console ウィンドウに出る
//    ・Play 中に保存した変更は、Stop した後に反映される
//    ・スクリプトの中でエラー (null の参照など) が起きても止まらない (Console に赤字で出て、そのメソッドだけ中断される)
//
//  ■ C++ / C# と違うところ
//    ・名前空間の物は :: で呼ぶ      Input::GetKey(KeyCode::Space)  Mathf::Sin(x)  Vector3::up  Time::deltaTime
//    ・new は要らない                Vector3 v = Vector3(1, 2, 3);
//    ・クラスの変数を使い回すときは @ (ハンドル)   Health@ hp = cast<Health>(other.GetComponent("Health"));
//      null かどうかは  if (hp is null) / if (hp !is null)
//    ・GameObject は if (target) で「入っているか / 消えていないか」を調べられる
//    ・文字列と数値は + でつなげる     "HP " + hp
//    ・switch は整数だけ。文字列は if / else if で比べる
//    ・VSCode に拡張機能「AngelScript Language Server」を入れると、補完とエラー表示が出る (as.predefined を読む)
//      色付けは、エディタからスクリプトを開いたときに自動で入る「EGGEngine AngelScript」が行う
//
//  ■ エンジン (C++) の機能を使う : #include
//    #include "EGGEngine/<コンポーネント名>.as"  … C++ のコンポーネントを同じ名前のクラスで読み書きできる
//        #include "EGGEngine/UIText.as"
//        UIText label(gameObject);   label.text = "HP " + hp;   label.color = Color::red;
//        #include "EGGEngine/MoveAction.as"
//        MoveAction move(gameObject);   move.speed = 3.0f;   move.Execute();      // 動作コンポーネントは Execute で動かす
//    #include "EGGEngine/Difficulty.as"           … 難易度 (Difficulty::Is("Hard") / Difficulty::Set("Easy"))
//    #include "EGGEngine/All.as"                  … 全部
//    使える物は Assets/Scripts/EGGEngine フォルダのファイル (エンジンが起動時に作る。自分で作った C++ のコンポーネントも入る)
// ============================================================================
class test : Component {
    // ------------------------------------------------------------------------
    // ■ Inspector に出す値
    //   外から見える変数 (private / protected を付けていない物) は Inspector に表示され、シーンファイルに保存される。
    //   使える型: float, int, bool, string, Vector3, Vector2, Color, KeyCode, GameObject, 自分で作った enum
    //   (コードに書いた値は「初期値」。Inspector で変えた値のほうが優先される)
    //   [Header("見出し")]      : Inspector に見出しを出す
    //   [HideInInspector]       : 外から見えても Inspector に出さない
    //   [SerializeField]        : private でも Inspector に出す
    //   [Asset(".png;.wav")]    : string を resources のファイルから選ぶ
    // ------------------------------------------------------------------------
    [Header("移動")]
    float moveSpeed = 5.0f;             // 1 秒あたりの移動量
    bool moveOnXZ = true;               // true: 地面の上 (X-Z 平面) を歩く / false: 横スクロール (X-Y 平面)
    float jumpPower = 6.0f;
    float gravity = 20.0f;

    KeyCode jumpKey = KeyCode::Space;   // キーも Inspector で選べる
    KeyCode shootKey = KeyCode::J;

    [Header("弾と体力")]
    GameObject bulletSource;            // Inspector でシーン内のオブジェクトを選ぶ (弾の元になるオブジェクト)
    float shootInterval = 0.3f;         // 連射の間隔 (秒)
    int maxHp = 3;
    float invincibleTime = 1.0f;        // ダメージを受けた後の無敵時間 (秒)
    string nextSceneName = "";          // HP が 0 になったら切り替えるシーン (空なら切り替えない)

    [SerializeField] private string enemyTag = "Enemy";
    [SerializeField] private string itemTag = "Item";

    [HideInInspector] int hp;

    private float velocityY;
    private float groundY;
    private bool isGrounded = true;
    private float shootTimer;
    private float invincibleTimer;
    private bool wasMoving;
    private GameObject cameraObject;

    void Start() {
        hp = maxHp;
        groundY = transform.position.y;
        cameraObject = GameObject::Find("Camera");          // 名前で探す
        GameObject boss = GameObject::FindWithTag("Boss");  // タグで探す
        if (boss) Debug::Log("ボスがいる: " + boss.name);
        Debug::Log(name + " の Start (HP " + hp + ")");      // Console ウィンドウに出る
    }

    void Update() {
        float dt = Time::deltaTime;     // 前のフレームからの経過秒。動く量は必ずこれを掛ける (フレームレートに左右されないように)
        UpdateMove(dt);
        UpdateJump(dt);
        UpdateShoot(dt);
        if (invincibleTimer > 0.0f) invincibleTimer -= dt;
        InputExamples();
    }

    void UpdateMove(float dt) {
        float x = Input::GetAxisRaw("Horizontal");       // 矢印キー・WASD・左スティック (-1〜1)
        float y = Input::GetAxisRaw("Vertical");
        Vector3 dir = moveOnXZ ? Vector3(x, 0.0f, y) : Vector3(x, y, 0.0f);
        if (dir.magnitude > 1.0f) dir = dir.normalized;     // 斜めが速くならないように
        transform.position += dir * moveSpeed * dt;

        bool isMoving = dir.sqrMagnitude > 0.0001f;
        if (isMoving && moveOnXZ) {
            Vector3 rot = transform.eulerAngles;
            rot.y = Mathf::Atan2(dir.x, dir.z) * Mathf::Rad2Deg;   // 進む向きを向く
            transform.eulerAngles = rot;
        }
        // Animation ウィンドウで作ったアニメーション (TransformAnimation) を再生 / 停止
        if (isMoving && !wasMoving) PlayAnimation("TransformAnimation");
        if (!isMoving && wasMoving) StopAnimation("TransformAnimation");
        wasMoving = isMoving;
    }

    void UpdateJump(float dt) {
        if (isGrounded && Input::GetKeyDown(jumpKey)) {     // GetKeyDown : 押した「瞬間」だけ true
            velocityY = jumpPower;
            isGrounded = false;
            RaiseEvent("Jumped");                           // 他のコンポーネントに知らせる (OnEvent で受け取れる)
        }
        if (isGrounded) return;
        velocityY -= gravity * dt;
        Vector3 pos = transform.position;
        pos.y += velocityY * dt;
        if (pos.y <= groundY) {                             // 地面に着いた
            pos.y = groundY;
            velocityY = 0.0f;
            isGrounded = true;
        }
        transform.position = pos;
    }

    void UpdateShoot(float dt) {
        shootTimer -= dt;
        if (bulletSource && Input::GetKey(shootKey) && shootTimer <= 0.0f) {
            shootTimer = shootInterval;
            GameObject bullet = Instantiate(bulletSource, transform.position + Vector3::up * 0.5f);
            if (bullet) bullet.SetActive(true);             // 元を非表示にしておいた場合も、複製は表示する
        }
    }

    void InputExamples() {
        if (Input::GetKeyDown(KeyCode::E)) Debug::Log("E を押した瞬間");
        if (Input::GetKeyUp(KeyCode::E)) Debug::Log("E を離した瞬間");
        if (Input::GetMouseButtonDown(0)) Debug::Log("左クリック " + Input::mousePosition);
        if (Input::gamePadConnected) {
            if (Input::GetButtonDown(GamePadButton::A)) Debug::Log("A ボタン");
            Vector2 stick = Input::leftStick;               // -1〜1 (少し倒しただけの値も入るので、小さい値は無視するとよい)
            if (stick.magnitude > 0.9f) Debug::Log("スティックを大きく倒している");
        }
    }

    void OnTriggerEnter(GameObject other) {
        if (other.CompareTag(itemTag)) {
            Destroy(other);
            RaiseEvent("ItemTaken");
            return;
        }
        if (other.CompareTag(enemyTag)) TakeDamage(1);
    }

    void OnCollisionEnter(GameObject other) {
        if (velocityY > 0.0f && other.transform.position.y > transform.position.y) velocityY = 0.0f;
    }

    void TakeDamage(int amount) {
        if (invincibleTimer > 0.0f) return;                 // 無敵中は無視
        hp -= amount;
        invincibleTimer = invincibleTime;
        Debug::Log("ダメージ! 残り HP " + hp);
        PlayAnimation("TransformAnimation#2");              // 同じ種類の 2 つ目は #2
        transform.position -= Forward() * 0.5f;
        RaiseEvent("PlayerDamaged");
        if (hp <= 0) Die();
    }

    void Die() {
        Debug::Log("やられた");
        RaiseEvent("PlayerDead");
        if (nextSceneName != "") {
            SceneManager::LoadScene(nextSceneName);         // シーン名で切り替え。次のフレームで切り替わる
        } else {
            gameObject.SetActive(false);                    // 非表示にする (Update も止まる)。Destroy(gameObject) なら消える
        }
    }

    Vector3 Forward() {
        float yaw = transform.eulerAngles.y * Mathf::Deg2Rad;
        return Vector3(Mathf::Sin(yaw), 0.0f, Mathf::Cos(yaw));     // transform.forward でも同じ
    }

    void OnEvent(const string &in eventName, GameObject sender) {
        if (eventName == "Heal") {
            hp = Mathf::Min(hp + 1, maxHp);
            Debug::Log(sender.name + " から回復してもらった (HP " + hp + ")");
        }
    }
}
