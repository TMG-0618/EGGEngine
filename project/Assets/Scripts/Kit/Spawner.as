// ============================================================================
//  Spawner.as : 敵やアイテムを一定の間隔で出す
//
//  ・prefab : 出す物の元 (非表示にしておいたオブジェクト)。複製して表示する
//  ・area の範囲 (このオブジェクトの位置が中心) のどこかに出す
//  ・maxAlive 個まで同時に出す。totalCount 個出したら終わり (0 なら無限)
//  ・totalCount 個出し終えて全部いなくなったら clearedEvent を出す (例 : Game.Clear でウェーブをクリア)
// ============================================================================
class Spawner : Component {
    GameObject prefab;
    float interval = 2.0f;
    float firstDelay = 0.5f;
    int maxAlive = 5;
    int totalCount = 0;                         // 0 = 無限
    Vector3 area = Vector3(6.0f, 0.0f, 6.0f);   // 出す範囲 (幅・高さ・奥行き)
    string clearedEvent = "";

    private array<GameObject> alive;
    private float timer;
    private int spawned;
    private bool cleared;

    void Start() {
        timer = firstDelay;
    }

    void Update() {
        for (int i = int(alive.length()) - 1; i >= 0; --i) {
            if (!alive[i] || !alive[i].activeInHierarchy) alive.removeAt(i);
        }
        bool finished = totalCount > 0 && spawned >= totalCount;
        if (finished) {
            if (!cleared && alive.length() == 0) {
                cleared = true;
                if (clearedEvent != "") RaiseEvent(clearedEvent);
            }
            return;
        }
        timer -= Time::deltaTime;
        if (timer > 0.0f || int(alive.length()) >= maxAlive || !prefab) return;
        timer = interval;
        Spawn();
    }

    // 1 つ出す (スクリプトからも呼べる)
    GameObject Spawn() {
        Vector3 offset = Vector3(Random::Range(-0.5f, 0.5f) * area.x, Random::Range(-0.5f, 0.5f) * area.y, Random::Range(-0.5f, 0.5f) * area.z);
        GameObject created = Instantiate(prefab, transform.position + offset);
        if (!created) return created;
        created.SetActive(true);
        alive.insertLast(created);
        ++spawned;
        return created;
    }
}
