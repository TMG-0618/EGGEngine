// ============================================================================
//  Patrol.as : 2 点の間を行ったり来たりする (動く床・巡回する敵)
//
//  ・最初の位置と、そこから offset だけ離れた位置の間を speed で往復する。端では waitTime 秒止まる
//  ・pingPong をオフにすると、端に着いたら最初の位置へ瞬間移動してくり返す (流れる床など)
// ============================================================================
class Patrol : Component {
    Vector3 offset = Vector3(4.0f, 0.0f, 0.0f);
    float speed = 2.0f;
    float waitTime = 0.5f;
    bool pingPong = true;
    bool faceDirection = false;                 // 進む方を向く (巡回する敵)

    private Vector3 start;
    private bool forward = true;
    private float wait;

    void Start() {
        start = transform.position;
    }

    void Update() {
        float dt = Time::deltaTime;
        if (wait > 0.0f) { wait -= dt; return; }
        Vector3 goal = forward ? start + offset : start;
        Vector3 pos = transform.position;
        Vector3 next = Vector3::MoveTowards(pos, goal, speed * dt);
        if (faceDirection && (next - pos).sqrMagnitude > 0.000001f) {
            Vector3 d = next - pos;
            Vector3 rot = transform.eulerAngles;
            rot.y = Mathf::Atan2(d.x, d.z) * Mathf::Rad2Deg;
            transform.eulerAngles = rot;
        }
        transform.position = next;
        if ((next - goal).sqrMagnitude < 0.0001f) {
            wait = waitTime;
            if (pingPong) forward = !forward;
            else transform.position = start;
        }
    }
}
