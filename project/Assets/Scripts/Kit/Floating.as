// ============================================================================
//  Floating.as : ふわふわ上下する (アイテム・浮いている足場など)
// ============================================================================
class Floating : Component {
    float height = 0.25f;                       // 揺れる幅
    float speed = 2.0f;                         // 1 秒に何回揺れるか
    Vector3 axis = Vector3(0.0f, 1.0f, 0.0f);

    private Vector3 basePosition;
    private float time;

    void Start() {
        basePosition = transform.localPosition;
        time = Random::Range(0.0f, 10.0f);      // みんな同じ動きにならないように
    }

    void Update() {
        time += Time::deltaTime;
        transform.localPosition = basePosition + axis.normalized * (Mathf::Sin(time * speed * Mathf::PI * 2.0f) * height);
    }
}
