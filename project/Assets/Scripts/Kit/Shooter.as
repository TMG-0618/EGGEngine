// ============================================================================
//  Shooter.as : 弾を撃つ (プレイヤーはボタンで、敵は自動で)
//
//  ・bullet : 弾の元 (Projectile を付けて、非表示にしておいたオブジェクト)。複製して撃つ
//  ・プレイヤー : fireKey / fireButton を押している間、interval 秒ごとに撃つ
//  ・敵 (autoFire) : aimTag の相手が range 以内にいれば、そちらへ向けて interval 秒ごとに撃つ
//  ・向き : PlayerMove2D があれば、その向いている方 (左右)。無ければこのオブジェクトの前 (forward)
// ============================================================================
class Shooter : Component {
    GameObject bullet;
    float interval = 0.25f;
    float bulletSpeed = 0.0f;                   // 0 なら弾の Projectile の speed のまま
    Vector3 offset = Vector3(0.0f, 0.5f, 0.0f); // 撃ち出す位置 (このオブジェクトの位置から)
    float muzzleDistance = 0.8f;                // 撃つ向きに、少し前から出す
    [Asset(".wav;.mp3;.ogg")] string shotSound = "";

    [Header("プレイヤー")]
    KeyCode fireKey = KeyCode::J;
    GamePadButton fireButton = GamePadButton::X;

    [Header("敵 (自動で撃つ)")]
    bool autoFire = false;
    string aimTag = "Player";
    float range = 12.0f;

    private float cooldown;

    void Update() {
        cooldown -= Time::deltaTime;
        if (cooldown > 0.0f || !bullet) return;
        if (autoFire) {
            GameObject target = GameObject::FindWithTag(aimTag);
            if (!target || !target.activeInHierarchy) return;
            Vector3 toTarget = target.transform.position - Origin();
            if (toTarget.magnitude > range) return;
            Fire(toTarget);
        } else if (Input::GetKey(fireKey) || Input::GetButton(fireButton)) {
            Fire(AimDirection());
        }
    }

    // dir の向きに 1 発撃つ (スクリプトからも呼べる)
    void Fire(Vector3 dir) {
        if (!bullet || dir.sqrMagnitude < 0.0001f) return;
        cooldown = interval;
        dir = dir.normalized;
        GameObject shot = Instantiate(bullet, Origin() + dir * muzzleDistance);
        if (!shot) return;
        Projectile@ projectile = cast<Projectile>(shot.GetComponent("Projectile"));
        if (projectile !is null) {
            projectile.direction = dir;
            if (bulletSpeed > 0.0f) projectile.speed = bulletSpeed;
            if (projectile.ignoreTag == "") projectile.ignoreTag = tag;     // 撃った側には当たらない
        }
        shot.transform.LookAt(shot.transform.position + dir);
        shot.SetActive(true);
        if (shotSound != "") Audio::Play(shotSound);
    }

    private Vector3 Origin() { return transform.position + offset; }

    private Vector3 AimDirection() {
        PlayerMove2D@ move2D = cast<PlayerMove2D>(GetComponent("PlayerMove2D"));
        if (move2D !is null) return move2D.facingDirection;
        Vector3 forward = transform.forward;
        return forward;
    }
}
