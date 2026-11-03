// ============================================================================
//  PlayerMove3D.as : 3D のプレイヤーの移動とジャンプ (WASD / 矢印キー / 左スティック、Space / A ボタン)
//
//  ・Rigidbody を付けていれば、物理 (重力・壁や床との衝突) で動く (おすすめ。groundFriction は 0 に)
//    付けていなければ、足元を Physics::Raycast で調べて床に立つ (壁は抜ける)
//  ・cameraObject を選ぶと、そのカメラから見た向きで動く (奥 = カメラの向いている方)
//  ・moveAnimation : 動いている間だけ再生する TransformAnimation (空なら何もしない)
// ============================================================================
class PlayerMove3D : Component {
    [Header("移動")]
    float speed = 5.0f;
    float acceleration = 40.0f;                 // 目標の速さに近づく速さ (大きいほどキビキビ)
    GameObject cameraObject;                    // この向きを基準に動く (空なら世界の向き)
    bool faceMoveDirection = true;              // 進む方を向く
    float turnSpeed = 720.0f;                   // 向きを変える速さ (度 / 秒)

    [Header("ジャンプ")]
    float jumpPower = 7.0f;
    int maxJumps = 1;                           // 2 で 2 段ジャンプ
    float gravity = 20.0f;                      // Rigidbody が無いときの重力
    float footOffset = 0.5f;                    // 中心から足元までの高さ (Rigidbody が無いとき)
    KeyCode jumpKey = KeyCode::Space;
    GamePadButton jumpButton = GamePadButton::A;
    [Asset(".wav;.mp3;.ogg")] string jumpSound = "";

    [Header("アニメーション")]
    string moveAnimation = "";

    private float velocityY;
    private int jumps;
    private bool grounded;
    private bool wasMoving;

    bool isGrounded { get const { return grounded; } }

    void Update() {
        float dt = Time::deltaTime;
        Vector3 dir = InputDirection();
        bool jumpPressed = Input::GetKeyDown(jumpKey) || Input::GetButtonDown(jumpButton);

        if (gameObject.hasRigidbody) {
            Vector3 v = gameObject.velocity;
            Vector3 target = dir * speed;
            Vector2 horizontal = Vector2::Lerp(Vector2(v.x, v.z), Vector2(target.x, target.z), Mathf::Clamp01(acceleration * dt / Mathf::Max(speed, 0.01f)));
            v.x = horizontal.x;
            v.z = horizontal.y;
            grounded = gameObject.isGrounded;
            if (grounded && v.y <= 0.01f) jumps = 0;
            if (jumpPressed && (grounded || jumps < maxJumps)) {
                v.y = jumpPower;
                jumps = grounded ? 1 : jumps + 1;
                if (jumpSound != "") Audio::Play(jumpSound);
            }
            gameObject.velocity = v;
        } else {
            Vector3 pos = transform.position + dir * speed * dt;
            if (grounded) jumps = 0;
            if (jumpPressed && (grounded || jumps < maxJumps)) {
                velocityY = jumpPower;
                jumps = grounded ? 1 : jumps + 1;
                grounded = false;
                if (jumpSound != "") Audio::Play(jumpSound);
            }
            velocityY -= gravity * dt;
            pos.y += velocityY * dt;
            // 足元に床があれば、その上に立つ
            RaycastHit hit;
            float reach = footOffset + 0.3f + Mathf::Max(0.0f, -velocityY * dt);
            grounded = false;
            if (velocityY <= 0.0f && Physics::Raycast(pos + Vector3::up * 0.3f, Vector3::down, reach + 0.3f, hit, gameObject)) {
                if (pos.y - footOffset <= hit.point.y + 0.02f) {
                    pos.y = hit.point.y + footOffset;
                    velocityY = 0.0f;
                    grounded = true;
                }
            }
            transform.position = pos;
        }

        bool moving = dir.sqrMagnitude > 0.0001f;
        if (moving && faceMoveDirection) {
            Vector3 rot = transform.eulerAngles;
            float targetYaw = Mathf::Atan2(dir.x, dir.z) * Mathf::Rad2Deg;
            rot.y = Mathf::MoveTowardsAngle(rot.y, targetYaw, turnSpeed * dt);
            transform.eulerAngles = rot;
        }
        if (moveAnimation != "") {
            if (moving && !wasMoving) PlayAnimation(moveAnimation);
            if (!moving && wasMoving) StopAnimation(moveAnimation);
        }
        wasMoving = moving;
    }

    // 入力 → 世界での向き (長さ 1 まで)
    private Vector3 InputDirection() {
        float x = Input::GetAxisRaw("Horizontal");
        float z = Input::GetAxisRaw("Vertical");
        Vector3 dir = Vector3(x, 0.0f, z);
        if (cameraObject) {
            float yaw = cameraObject.transform.eulerAngles.y * Mathf::Deg2Rad;
            Vector3 forward = Vector3(Mathf::Sin(yaw), 0.0f, Mathf::Cos(yaw));
            Vector3 right = Vector3(Mathf::Cos(yaw), 0.0f, -Mathf::Sin(yaw));
            dir = right * x + forward * z;
        }
        if (dir.magnitude > 1.0f) dir = dir.normalized;
        return dir;
    }
}
