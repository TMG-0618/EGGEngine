// ============================================================================
//  EnemyChase.as : 相手 (targetTag) が近くに来たら追いかける
//
//  ・plane = XZ : 3D の地面の上を追う / XY : 2D の横スクロール (左右だけ追う。重力は Rigidbody に任せる)
//  ・detectRange 以内に入ったら追い始め、loseRange より離れたら止まる (returnHome なら元の場所へ戻る)
//  ・Rigidbody を付けていれば物理で動く (壁で止まる)。無ければそのまま動く
// ============================================================================
enum ChasePlane { XZ, XY }

class EnemyChase : Component {
    string targetTag = "Player";
    ChasePlane plane = ChasePlane::XZ;
    float speed = 2.5f;
    float detectRange = 8.0f;
    float loseRange = 14.0f;
    float stopDistance = 0.8f;
    bool returnHome = false;
    bool faceTarget = true;
    float turnSpeed = 360.0f;
    string moveAnimation = "";

    private bool chasing;
    private Vector3 home;
    private bool wasMoving;

    void Start() {
        home = transform.position;
    }

    void Update() {
        float dt = Time::deltaTime;
        GameObject target = GameObject::FindWithTag(targetTag);
        Vector3 pos = transform.position;
        Vector3 goal = pos;
        if (target && target.activeInHierarchy) {
            Vector3 toTarget = Flatten(target.transform.position - pos);
            float distance = toTarget.magnitude;
            if (!chasing && distance <= detectRange) chasing = true;
            if (chasing && distance > loseRange) chasing = false;
            if (chasing && distance > stopDistance) goal = pos + toTarget;
        } else {
            chasing = false;
        }
        if (!chasing && returnHome) goal = pos + Flatten(home - pos);

        Vector3 dir = Flatten(goal - pos);
        bool moving = dir.magnitude > 0.05f;
        dir = moving ? dir.normalized : Vector3::zero;

        if (gameObject.hasRigidbody) {
            Vector3 v = gameObject.velocity;
            v.x = dir.x * speed;
            if (plane == ChasePlane::XZ) v.z = dir.z * speed;
            gameObject.velocity = v;
        } else {
            transform.position = pos + dir * speed * dt;
        }

        if (moving && faceTarget) {
            Vector3 rot = transform.eulerAngles;
            float targetYaw = plane == ChasePlane::XZ ? Mathf::Atan2(dir.x, dir.z) * Mathf::Rad2Deg : (dir.x >= 0.0f ? 90.0f : -90.0f);
            rot.y = Mathf::MoveTowardsAngle(rot.y, targetYaw, turnSpeed * dt);
            transform.eulerAngles = rot;
        }
        if (moveAnimation != "") {
            if (moving && !wasMoving) PlayAnimation(moveAnimation);
            if (!moving && wasMoving) StopAnimation(moveAnimation);
        }
        wasMoving = moving;
    }

    private Vector3 Flatten(Vector3 v) {
        if (plane == ChasePlane::XZ) v.y = 0.0f;
        else { v.y = 0.0f; v.z = 0.0f; }
        return v;
    }
}
