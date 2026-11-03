// ============================================================================
//  KillZone.as : 触れたら倒れる場所 (落下・溶岩・画面の外など)。トリガーのコライダーにしておく
//  ・相手に Health があれば倒す (Health の deathEvent が出る)。無ければ消す
//  ・belowY を使うと、コライダーが無くても、targetTag の物がその高さより下に落ちたら倒す
// ============================================================================
class KillZone : Component {
    string targetTag = "";                      // 空 = 誰でも
    bool useBelowY = false;
    float belowY = -10.0f;

    void OnTriggerEnter(GameObject other) { Kill(other); }
    void OnCollisionEnter(GameObject other) { Kill(other); }

    void Update() {
        if (!useBelowY || targetTag == "") return;
        array<GameObject>@ targets = GameObject::FindGameObjectsWithTag(targetTag);
        for (uint i = 0; i < targets.length(); ++i) {
            if (targets[i].activeInHierarchy && targets[i].transform.position.y < belowY) Kill(targets[i]);
        }
    }

    private void Kill(GameObject other) {
        if (targetTag != "" && !other.CompareTag(targetTag)) return;
        Health@ health = cast<Health>(other.GetComponent("Health"));
        if (health !is null) {
            health.Kill();
        } else {
            Destroy(other);
        }
    }
}
