// ============================================================================
//  ItemPickup.as : 取ると消えるアイテム (コイン・回復・鍵など)
//
//  ・targetTag の相手が触れたら (トリガーのコライダーにしておく)、点数を足す / 回復する / イベントを出して消える
//  ・その場でくるくる回る (spinSpeed)
// ============================================================================
class ItemPickup : Component {
    string targetTag = "Player";
    int score = 10;                             // ScoreManager に足す点数
    int heal = 0;                               // 取った相手の Health を回復する量
    string pickupEvent = "";                    // 出すイベント (例 : Item.Key)
    [Asset(".wav;.mp3;.ogg")] string pickSound = "";
    GameObject pickEffect;                      // 取ったところに出すオブジェクト
    float spinSpeed = 120.0f;

    private bool taken;

    void Update() {
        if (spinSpeed != 0.0f) transform.Rotate(0.0f, spinSpeed * Time::deltaTime, 0.0f);
    }

    void OnTriggerEnter(GameObject other) { Take(other); }
    void OnCollisionEnter(GameObject other) { Take(other); }

    private void Take(GameObject other) {
        if (taken || (targetTag != "" && !other.CompareTag(targetTag))) return;
        taken = true;
        if (heal > 0) {
            Health@ health = cast<Health>(other.GetComponent("Health"));
            if (health !is null) health.Heal(heal);
        }
        if (score != 0) RaiseEvent("Score.Add:" + score);
        if (pickupEvent != "") RaiseEvent(pickupEvent);
        if (pickSound != "") Audio::Play(pickSound);
        if (pickEffect) {
            GameObject effect = Instantiate(pickEffect, transform.position);
            if (effect) effect.SetActive(true);
        }
        Destroy(gameObject);
    }
}
