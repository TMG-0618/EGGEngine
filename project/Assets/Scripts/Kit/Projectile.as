// ============================================================================
//  Projectile.as : まっすぐ飛ぶ弾 (Shooter が複製して撃つ)
//
//  ・direction の向きに speed で飛ぶ (Shooter が向きを入れる。自分で置いたときは前 (forward) へ)
//  ・lifeTime 秒たつか、何かに当たったら消える
//  ・targetTag の相手に当たったら、その Health を damage 減らす
//  ・弾の元のオブジェクトは非表示 (active オフ) にしておく。Shooter が複製して表示する
// ============================================================================
class Projectile : Component {
    float speed = 12.0f;
    int damage = 1;
    string targetTag = "Enemy";                 // ダメージを与える相手 (空なら Health を持つ誰でも)
    float lifeTime = 3.0f;
    bool destroyOnHit = true;
    string ignoreTag = "";                      // 当たっても消えない相手 (撃った側の tag など)
    GameObject hitEffect;                       // 当たったところに出すオブジェクト

    Vector3 direction;                          // 飛ぶ向き (0 なら forward)

    private float age;

    void Start() {
        if (direction.sqrMagnitude < 0.0001f) direction = transform.forward;
        direction = direction.normalized;
    }

    void Update() {
        float dt = Time::deltaTime;
        transform.position += direction * speed * dt;
        age += dt;
        if (age >= lifeTime) Destroy(gameObject);
    }

    void OnTriggerEnter(GameObject other) { Hit(other); }
    void OnCollisionEnter(GameObject other) { Hit(other); }

    private void Hit(GameObject other) {
        if (ignoreTag != "" && other.CompareTag(ignoreTag)) return;
        if (other.GetComponent("Projectile") !is null) return;     // 弾同士は無視
        if (targetTag == "" || other.CompareTag(targetTag)) {
            Health@ health = cast<Health>(other.GetComponent("Health"));
            if (health !is null) health.Damage(damage, gameObject);
        } else if (other.CompareTag("Player") || other.CompareTag("Enemy")) {
            return;                                 // 狙っていないキャラはすり抜ける
        }
        if (hitEffect) {
            GameObject effect = Instantiate(hitEffect, transform.position);
            if (effect) effect.SetActive(true);
        }
        if (destroyOnHit) Destroy(gameObject);
    }
}
