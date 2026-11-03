// ============================================================================
//  DamageOnTouch.as : さわった相手 (targetTag) の Health を減らす (敵の体・トゲ・炎など)
//
//  ・トリガー (Is Trigger) のコライダーでも、普通のコライダーでも反応する
//  ・相手が触れている間、相手の無敵が切れるたびに何度でもダメージを与える (stayDamage)
//  ・destroyOnHit をオンにすると、当てたら自分が消える (使い捨ての罠など)
// ============================================================================
class DamageOnTouch : Component {
    int damage = 1;
    string targetTag = "Player";                // この tag の相手だけ (空なら誰でも)
    bool stayDamage = true;                     // 触れている間はくり返しダメージ
    bool destroyOnHit = false;

    private array<GameObject> touching;

    void OnTriggerEnter(GameObject other) { Begin(other); }
    void OnCollisionEnter(GameObject other) { Begin(other); }
    void OnTriggerExit(GameObject other) { End(other); }
    void OnCollisionExit(GameObject other) { End(other); }

    void Update() {
        if (!stayDamage) return;
        for (int i = int(touching.length()) - 1; i >= 0; --i) {
            if (!touching[i] || !touching[i].activeInHierarchy) { touching.removeAt(i); continue; }
            Hit(touching[i]);
        }
    }

    private void Begin(GameObject other) {
        if (targetTag != "" && !other.CompareTag(targetTag)) return;
        Hit(other);
        if (stayDamage && touching.find(other) < 0) touching.insertLast(other);
    }

    private void End(GameObject other) {
        int index = touching.find(other);
        if (index >= 0) touching.removeAt(index);
    }

    private void Hit(GameObject other) {
        Health@ health = cast<Health>(other.GetComponent("Health"));
        if (health is null) return;
        if (health.Damage(damage, gameObject) && destroyOnHit) Destroy(gameObject);
    }
}
