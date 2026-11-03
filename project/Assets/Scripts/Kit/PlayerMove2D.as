// ============================================================================
//  PlayerMove2D.as : 2D のプレイヤーの移動 (X-Y 平面。カメラは +Z の向きに見る)
//
//  ・横スクロール (topDown オフ) : 左右に歩いてジャンプ (Space / A ボタン)。maxJumps で 2 段ジャンプ
//  ・見下ろし (topDown オン)     : 上下左右に動く (重力なし)
//  ・Rigidbody を付けていれば物理で動く (おすすめ。groundFriction は 0 に)。無ければ足元を Raycast で調べて床に立つ
//  ・向き : faceMode = Rotate なら Y 軸で回す (右 rightYaw / 左 leftYaw)、FlipX なら拡大率の X を反転する
//    Shooter はこの向き (facingDirection) へ撃つ
// ============================================================================
enum FaceMode2D { Rotate, FlipX, None }

class PlayerMove2D : Component {
    [Header("移動")]
    float speed = 6.0f;
    float acceleration = 50.0f;
    bool topDown = false;

    [Header("ジャンプ (横スクロール)")]
    float jumpPower = 9.0f;
    int maxJumps = 1;
    float gravity = 25.0f;                      // Rigidbody が無いときの重力
    float footOffset = 0.5f;                    // 中心から足元までの高さ (Rigidbody が無いとき)
    KeyCode jumpKey = KeyCode::Space;
    GamePadButton jumpButton = GamePadButton::A;
    [Asset(".wav;.mp3;.ogg")] string jumpSound = "";

    [Header("向き")]
    FaceMode2D faceMode = FaceMode2D::Rotate;
    float rightYaw = 90.0f;
    float leftYaw = -90.0f;

    [Header("アニメーション")]
    string moveAnimation = "";

    private float velocityY;
    private int jumps;
    private bool grounded;
    private float facing = 1.0f;
    private bool wasMoving;
    private float baseScaleX = 1.0f;

    // 向いている方 (右 = (1, 0, 0) / 左 = (-1, 0, 0))
    Vector3 facingDirection { get const { return Vector3(facing, 0.0f, 0.0f); } }
    bool isGrounded { get const { return grounded; } }

    void Start() {
        baseScaleX = Mathf::Abs(transform.localScale.x);
        ApplyFacing();
    }

    void Update() {
        float dt = Time::deltaTime;
        float x = Input::GetAxisRaw("Horizontal");
        float y = topDown ? Input::GetAxisRaw("Vertical") : 0.0f;
        Vector3 dir = Vector3(x, y, 0.0f);
        if (dir.magnitude > 1.0f) dir = dir.normalized;
        bool jumpPressed = !topDown && (Input::GetKeyDown(jumpKey) || Input::GetButtonDown(jumpButton));

        if (gameObject.hasRigidbody) {
            Vector3 v = gameObject.velocity;
            float k = Mathf::Clamp01(acceleration * dt / Mathf::Max(speed, 0.01f));
            v.x = Mathf::Lerp(v.x, dir.x * speed, k);
            if (topDown) v.y = Mathf::Lerp(v.y, dir.y * speed, k);
            v.z = 0.0f;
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
            if (!topDown) {
                if (grounded) jumps = 0;
                if (jumpPressed && (grounded || jumps < maxJumps)) {
                    velocityY = jumpPower;
                    jumps = grounded ? 1 : jumps + 1;
                    grounded = false;
                    if (jumpSound != "") Audio::Play(jumpSound);
                }
                velocityY -= gravity * dt;
                pos.y += velocityY * dt;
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
            }
            transform.position = pos;
        }

        if (Mathf::Abs(x) > 0.1f) {
            float newFacing = x > 0.0f ? 1.0f : -1.0f;
            if (newFacing != facing) {
                facing = newFacing;
                ApplyFacing();
            }
        }
        bool moving = dir.sqrMagnitude > 0.0001f;
        if (moveAnimation != "") {
            if (moving && !wasMoving) PlayAnimation(moveAnimation);
            if (!moving && wasMoving) StopAnimation(moveAnimation);
        }
        wasMoving = moving;
    }

    private void ApplyFacing() {
        if (faceMode == FaceMode2D::Rotate) {
            Vector3 rot = transform.eulerAngles;
            rot.y = facing > 0.0f ? rightYaw : leftYaw;
            transform.eulerAngles = rot;
        } else if (faceMode == FaceMode2D::FlipX) {
            Vector3 s = transform.localScale;
            s.x = baseScaleX * facing;
            transform.localScale = s;
        }
    }
}
