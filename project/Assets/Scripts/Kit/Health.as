// ============================================================================
//  Health.as : 体力 (プレイヤーにも敵にも付ける)
//
//  ・DamageOnTouch / Projectile / KillZone から Damage() が呼ばれて減る。0 になったら倒れる
//  ・ダメージを受けたら invincibleTime の間は無敵 (ぷるぷる震える)
//  ・倒れたら : deathEvent を出す / scoreValue 点を足す / deathEffect を出す / 消える (destroyOnDeath)
//  ・体力を UI に出す : gaugeName を UIGauge の max と data に選ぶとゲージ、
//                       UIText の値に gaugeName を選ぶと数字 (%d) が出る
//  ・スクリプトから : Health@ h = cast<Health>(obj.GetComponent("Health")); h.Damage(1, gameObject); h.Heal(1);
//  ・イベント "Heal:<量>" を受け取ると回復する (sender がこのオブジェクトのときだけ。HP 回復アイテム用)
//  ・damagePopup : ダメージの数字のひな形 (UICanvas の子の、UIText + DamagePopup の非表示のオブジェクト)。
//                  選ぶと、ダメージを受けるたびに頭の上 (popupHeight) に数字が出る
// ============================================================================
class Health : Component {
    [Header("体力")]
    int maxHp = 3;
    float invincibleTime = 0.6f;                // ダメージの後の無敵時間 (秒)
    float knockback = 3.0f;                     // ダメージで押し返される強さ (0 で押されない)

    [Header("倒れたとき")]
    bool destroyOnDeath = true;                 // 消える (オフなら非表示にするだけ)
    string deathEvent = "";                     // 出すイベント (例 : プレイヤーなら Game.Over)
    int scoreValue = 0;                         // 足す点数 (ScoreManager)
    GameObject deathEffect;                     // 出すオブジェクト (爆発など。非表示にしておいた物を複製する)

    [Header("見た目と音")]
    float hitShake = 0.15f;                     // ダメージで震える大きさ (拡大率。0 で震えない)
    [Asset(".wav;.mp3;.ogg")] string hitSound = "";
    [Asset(".wav;.mp3;.ogg")] string deathSound = "";
    GameObject damagePopup;                     // ダメージの数字のひな形 (空なら出さない)
    float popupHeight = 1.0f;                   // 数字を出す高さ (このオブジェクトの位置から上へ)

    [Header("UI")]
    string gaugeName = "";                      // UIGauge / UIText に出す名前 (例 : Player HP)

    [HideInInspector] int hp;
    private float invincibleTimer;
    private bool dead;
    private Vector3 baseScale;

    bool isDead { get const { return dead; } }
    bool isInvincible { get const { return invincibleTimer > 0.0f; } }

    void Start() {
        hp = maxHp;
        dead = false;
        baseScale = transform.localScale;
        ShowHp();
    }

    void Update() {
        if (invincibleTimer <= 0.0f) return;
        invincibleTimer -= Time::deltaTime;
        // 無敵の間は震える (終わったら元の大きさ)
        float wave = invincibleTimer > 0.0f ? Mathf::Sin(invincibleTimer * 60.0f) * hitShake * Mathf::Clamp01(invincibleTimer / invincibleTime) : 0.0f;
        if (hitShake > 0.0f) transform.localScale = baseScale * (1.0f + wave);
    }

    // ダメージを受ける。受けたら true (無敵中・倒れた後は false)
    bool Damage(int amount, GameObject from = GameObject()) {
        if (dead || amount <= 0 || invincibleTimer > 0.0f) return false;
        hp = Mathf::Max(0, hp - amount);
        ShowHp();
        if (hitSound != "") Audio::Play(hitSound);
        if (damagePopup) Effects::ShowDamage(damagePopup, transform.position + Vector3(0.0f, popupHeight, 0.0f), amount);
        RaiseEvent(name + ".Damaged");
        if (hp <= 0) {
            Die();
            return true;
        }
        invincibleTimer = invincibleTime;
        if (from && knockback > 0.0f) Push(from);
        return true;
    }

    void Heal(int amount) {
        if (dead || amount <= 0) return;
        hp = Mathf::Min(maxHp, hp + amount);
        ShowHp();
    }

    // すぐ倒れる (落下など)
    void Kill() {
        if (dead) return;
        hp = 0;
        ShowHp();
        Die();
    }

    void OnEvent(const string &in eventName, GameObject sender) {
        if (sender == gameObject && eventName.findFirst("Heal:") == 0) Heal(parseInt(eventName.substr(5)));
    }

    private void Push(GameObject from) {
        Vector3 away = transform.position - from.transform.position;
        away.y = 0.0f;
        if (away.sqrMagnitude < 0.0001f) return;
        away = away.normalized * knockback;
        if (gameObject.hasRigidbody) {
            gameObject.velocity = Vector3(away.x, knockback * 0.5f, away.z);
        } else {
            transform.position += away * 0.1f;
        }
    }

    private void Die() {
        dead = true;
        if (hitShake > 0.0f) transform.localScale = baseScale;
        if (deathSound != "") Audio::Play(deathSound);
        if (deathEffect) {
            GameObject effect = Instantiate(deathEffect, transform.position);
            if (effect) effect.SetActive(true);
        }
        if (scoreValue != 0) Events::Raise("Score.Add:" + scoreValue, gameObject);
        RaiseEvent(name + ".Dead");
        if (deathEvent != "") RaiseEvent(deathEvent);
        if (destroyOnDeath) Destroy(gameObject);
        else gameObject.SetActive(false);
    }

    private void ShowHp() {
        if (gaugeName == "") return;
        UI::SetGauge(gaugeName, float(hp), float(maxHp));
        UI::SetValue(gaugeName, hp);
    }
}
