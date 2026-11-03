// ============================================================================
//  Lifetime.as : seconds 秒たったら消える (エフェクト・弾・一時的な物)
//  ・shrink をオンにすると、最後の 0.3 秒で小さくなって消える
// ============================================================================
class Lifetime : Component {
    float seconds = 2.0f;
    bool shrink = false;

    private float age;
    private Vector3 baseScale;

    void Start() {
        baseScale = transform.localScale;
    }

    void Update() {
        age += Time::deltaTime;
        if (shrink) {
            float t = Mathf::Clamp01((seconds - age) / 0.3f);
            transform.localScale = baseScale * t;
        }
        if (age >= seconds) Destroy(gameObject);
    }
}
